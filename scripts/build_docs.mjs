import { mkdir, readFile, readdir, writeFile } from "node:fs/promises";
import { dirname, join } from "node:path";
import MarkdownIt from "markdown-it";

const args = process.argv.slice(2);
const buildSite = args[0] === "--site";
const [sourceDir, output, basePath = ""] = buildSite ? args.slice(1) : args;
const markdown = new MarkdownIt({ html: false });

const renderLink = markdown.renderer.rules.link_open;
markdown.renderer.rules.link_open = (tokens, index, options, env, renderer) => {
    const token = tokens[index];
    if (env.siteLink) token.attrSet("href", env.siteLink(token.attrGet("href")));
    return renderLink
        ? renderLink(tokens, index, options, env, renderer)
        : renderer.renderToken(tokens, index, options);
};

function headingText(token) {
    return token.children
        .filter(({ type }) => type === "text" || type === "code_inline" || type === "image")
        .map(({ content }) => content)
        .join("")
        .trim();
}

function headingId(title, used) {
    const slug = title.normalize("NFKD").toLowerCase()
        .replace(/\p{Mark}/gu, "")
        .replace(/[^a-z0-9]+/g, "-")
        .replace(/^-|-$/g, "");
    const base = "section-" + (slug || "heading");
    let id = base;
    for (let suffix = 2; used.has(id); ++suffix) {
        id = base + "-" + suffix;
    }
    used.add(id);
    return id;
}

function cppString(value) {
    let index = 0;
    let delimiter;
    do {
        delimiter = "docs" + index++;
    } while (value.includes(")" + delimiter + '"'));
    return 'R"' + delimiter + "(" + value + ")" + delimiter + '"';
}

async function readChapter({ file, slug }) {
    const env = {};
    const tokens = markdown.parse(await readFile(join(sourceDir, file), "utf8"), env);
    if (tokens[0]?.tag !== "h1" || tokens[0]?.type !== "heading_open") {
        throw new Error(file + " must start with an H1 title");
    }
    const title = headingText(tokens[1]);
    if (!title) throw new Error(file + " has an empty title");
    const body = tokens.slice(3);
    const outline = [];
    const used = new Set();
    for (const [index, token] of body.entries()) {
        if (token.type !== "heading_open") continue;
        if (token.tag === "h1") throw new Error(file + " has more than one H1");
        const label = headingText(body[index + 1]);
        const id = headingId(label, used);
        token.attrSet("id", id);
        if (token.tag === "h2" || token.tag === "h3") outline.push({ label, id });
    }
    const render = siteLink => markdown.renderer.render(body, markdown.options, { ...env, siteLink });
    return { slug, title, render, outline };
}

async function readChapters() {
    const files = (await readdir(sourceDir))
        .filter(file => file.endsWith(".md"))
        .map(file => {
            const match = /^([1-9]\d*)_([A-Za-z0-9]+(?:_[A-Za-z0-9]+)*)\.md$/.exec(file);
            if (!match) throw new Error("Invalid chapter filename " + file);
            const slug = match[2].toLowerCase().replaceAll("_", "-");
            return { file, number: Number(match[1]), slug };
        })
        .sort((left, right) => left.number - right.number);
    if (!files.length) throw new Error("No documentation chapters found");
    const slugs = new Set();
    for (const [index, entry] of files.entries()) {
        if (entry.number !== index + 1)
            throw new Error("Expected chapter " + (index + 1) + " at " + entry.file);
        if (/^\d+$/.test(entry.slug))
            throw new Error("Numeric-only chapter slug in " + entry.file);
        if (slugs.has(entry.slug))
            throw new Error("Duplicate chapter slug " + entry.slug + " in " + entry.file);
        slugs.add(entry.slug);
    }

    return Promise.all(files.map(readChapter));
}

async function writeHeader(chapters, outputFile) {
    const outlines = chapters.map(({ outline }, index) => {
        const rows = outline.map(({ id, label }) =>
            "    {" + cppString(id) + ", " + cppString(label) + "},").join("\n");
        return "inline constexpr std::array<Heading, " + outline.length +
            "> outline_" + index + "{{\n" + rows + "\n}};";
    });
    const entries = chapters.map(({ slug, title, render }, index) =>
        "    {" + cppString(slug) + ", " + cppString(title) + ", " + cppString(render()) +
        ", outline_" + index + "},");
    const output = [
        "// Generated from the numbered Markdown chapters.",
        "#pragma once", "",
        "#include <array>", "#include <span>", "#include <string_view>", "",
        "namespace APP_NAMESPACE::docs_content {", "",
        "struct Heading { std::string_view id, label; };",
        "struct Chapter {",
        "    std::string_view slug, title, html;",
        "    std::span<const Heading> outline;",
        "};", "",
        ...outlines, "",
        "inline constexpr std::array<Chapter, " + chapters.length + "> chapters{{",
        ...entries, "}};", "", "}", "",
    ].join("\n");
    await mkdir(dirname(outputFile), { recursive: true });
    const previous = await readFile(outputFile, "utf8").catch(error => {
        if (error.code !== "ENOENT") throw error;
    });
    if (previous !== output) await writeFile(outputFile, output, "utf8");
}

try {
    const chapters = await readChapters();
    if (buildSite) {
        const { writeSite } = await import("./docs_site.mjs");
        await writeSite(chapters, output, basePath, markdown.utils.escapeHtml);
    } else {
        await writeHeader(chapters, output);
    }
} catch (error) {
    console.error("Documentation build failed. " + error.message);
    process.exitCode = 1;
}
