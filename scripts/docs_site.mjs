import { copyFile, mkdir, writeFile } from "node:fs/promises";
import { join } from "node:path";

const demoOrigin = "http://127.0.0.1:8080";

function renderPage(chapters, index, basePath, escapeHtml) {
    const chapter = chapters[index];
    const title = escapeHtml(chapter.title);
    const home = basePath + "/";
    const chapterUrl = slug => basePath + "/docs/" + slug + "/";
    const links = chapters.map((entry, position) => {
        const current = position === index ? ' aria-current="page"' : "";
        return `<li><a href="${chapterUrl(entry.slug)}"${current}>${escapeHtml(entry.title)}</a></li>`;
    }).join("\n");
    const navigation = `<ul class="docs-chapters">${links}</ul>`;

    const outline = chapter.outline.length ? `<ul class="docs-outline">${chapter.outline
        .map(({ id, label }) => `<li><a href="#${id}">${escapeHtml(label)}</a></li>`)
        .join("\n")}</ul>` : "";
    const pagination = (entry, rel, label) => entry
        ? `<a rel="${rel}" href="${chapterUrl(entry.slug)}"><span>${label}</span>${escapeHtml(entry.title)}</a>`
        : "";
    const body = chapter.render(href => {
        if (href === "/" || href === "/todos") return demoOrigin + href;
        return href.replace(/^\/docs(?:\/([a-z0-9-]+))?\/?(?=[?#]|$)/, (_, slug) =>
            slug ? chapterUrl(slug) : home);
    });

    return `<!doctype html>
<html lang="en">
<head>
    <meta charset="utf-8">
    <meta name="viewport" content="width=device-width, initial-scale=1">
    <title>${title} · App Template</title>
    <script src="${home}assets/theme.js"></script>
    <link rel="stylesheet" href="${home}assets/demo.css">
</head>
<body class="docs-page antialiased">
    <a class="docs-skip" href="#main-content">Skip to content</a>
    <header class="docs-header">
        <div class="docs-header-inner">
            <a class="docs-brand" href="${home}">App Template <span>Docs</span></a>
            <div class="docs-header-actions">
                <button type="button" role="switch" aria-checked="true" class="theme-switch" data-theme-switch hidden>
                    <span class="theme-track" aria-hidden="true"></span>
                    Dark mode
                </button>
            </div>
        </div>
    </header>
    <div class="docs-layout">
        <nav class="docs-sidebar" aria-label="Chapters">
            <p class="docs-nav-label">Documentation</p>
            ${navigation}
        </nav>
        <main id="main-content" class="docs-main" tabindex="-1">
            <div class="docs-mobile-navigation">
                <details>
                    <summary>Chapters</summary>
                    <nav aria-label="Chapters">${navigation}</nav>
                </details>
                ${outline ? `<details>
                    <summary>On this page</summary>
                    <nav aria-label="On this page">${outline}</nav>
                </details>` : ""}
            </div>
            <article class="docs-article" aria-labelledby="chapter-title">
                <h1 id="chapter-title">${title}</h1>
                <div class="docs-prose">${body}</div>
            </article>
            <nav class="docs-pagination" aria-label="Previous and next chapters">
                ${pagination(chapters[index - 1], "prev", "Previous")}
                ${pagination(chapters[index + 1], "next", "Next")}
            </nav>
        </main>
        ${outline ? `<nav class="docs-toc" aria-label="On this page">
            <p class="docs-nav-label">On this page</p>
            ${outline}
        </nav>` : ""}
    </div>
</body>
</html>
`;
}

export async function writeSite(chapters, outputDir, basePath, escapeHtml) {
    basePath = basePath.replace(/\/$/, "");
    if (!/^(?:\/[\w.-]+)*$/.test(basePath) ||
        basePath.split("/").some(segment => segment === "." || segment === "..")) {
        throw new Error("Invalid documentation site base path");
    }

    const assets = join(outputDir, "assets");
    await mkdir(assets, { recursive: true });
    const pages = chapters.map((_, index) => renderPage(chapters, index, basePath, escapeHtml));
    await Promise.all([
        writeFile(join(outputDir, "index.html"), pages[0]),
        ...["demo.css", "theme.js"].map(file =>
            copyFile(new URL("../public/" + file, import.meta.url), join(assets, file))),
        ...chapters.map(async ({ slug }, index) => {
            const dir = join(outputDir, "docs", slug);
            await mkdir(dir, { recursive: true });
            await writeFile(join(dir, "index.html"), pages[index]);
        }),
    ]);
}
