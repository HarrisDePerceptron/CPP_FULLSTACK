set_project("drakoforge")
set_languages("cxx26")
add_rules("mode.debug", "mode.release")
add_rules("plugin.compile_commands.autoupdate", { outputdir = "build", lsp = "clangd" })
set_policy("package.requires_lock", true)
set_policy("run.autobuild", true)

if is_host("macosx") then
	-- Autoconf cannot use the older m4 shipped with macOS.
	add_requireconfs("**.m4", { version = ">=1.4.16", override = true })
end

add_requires("drogon v1.9.12", { configs = { cpp20 = true, sqlite3 = true } })
add_requires("glaze v7.0.2", "jwt-cpp 0.7.2")
add_requires("magic_enum v0.9.8")
add_requires("libsodium", "catch2 3.x")

option("app_namespace")
set_default("App")
set_showmenu(true)
set_description("C++ namespace for the application")
option_end()

option("sanitizers")
set_default(false)
set_showmenu(true)
set_description("Enable AddressSanitizer and UndefinedBehaviorSanitizer for project targets")
option_end()

option("docs")
set_default(true)
set_showmenu(true)
set_description("Compile the built-in documentation site")
option_end()

rule("app.sanitizers")
on_load(function(target)
	if has_config("sanitizers") then
		target:set("policy", "build.sanitizer.address", true)
		target:set("policy", "build.sanitizer.undefined", true)
	end
end)
rule_end()

add_rules("app.sanitizers")

target("format_cpp")
set_kind("phony")
set_default(false)
set_policy("build.fence", true)
on_build(function()
	import("lib.detect.find_tool")

	local tool = find_tool("clang-format")
	local formatter = tool and tool.program
	if not formatter and is_host("macosx") then
		formatter = try {
			function()
				local output = os.iorunv("xcrun", {"--find", "clang-format"})
				return output:trim()
			end
		}
	end
	assert(formatter, "Install clang-format and add it to PATH, or select an Xcode toolchain that includes it.")

	local root = os.projectdir()
	local args = {"-i", "--style=file"}
	for _, directory in ipairs({"src", "tests"}) do
		table.join2(args, os.files(path.join(root, directory, "**.h")))
		table.join2(args, os.files(path.join(root, directory, "**.cpp")))
	end
	cprint("${color.build.target}Formatting C++ files")
	os.vrunv(formatter, args)
end)
target_end()

target("drakoforge_core")
on_config(function(target)
	local name = get_config("app_namespace")
	assert(
		type(name) == "string" and name:match("^[A-Za-z_][A-Za-z0-9_]*$"),
		"app_namespace must be a single C++ identifier"
	)
	assert(
		target:check_cxxsnippets({ namespace_name = "namespace " .. name .. " {}" }),
		"app_namespace must be a valid C++ namespace identifier"
	)
end)
set_kind("static")
add_deps("format_cpp")
add_options("app_namespace")
add_defines("APP_NAMESPACE=$(app_namespace)", { public = true })
add_files("src/framework/**.cpp")
add_includedirs("src", { public = true })
add_packages("drogon", "glaze", "jwt-cpp", "libsodium", "magic_enum", { public = true })

target("app_core")
set_kind("static")
add_files("src/app/**.cpp")
add_deps("drakoforge_core", { public = true })
add_deps("format_cpp")
if has_config("docs") then
	add_defines("APP_INCLUDE_DOCS")
	on_load(function(target)
		target:add("includedirs", path.join(target:autogendir(), "docs"))
	end)
	before_build(function(target)
		import("core.project.depend")
		import("lib.detect.find_tool")

		local root = os.projectdir()
		local source = path.join(root, "docs")
		local script = path.join(root, "scripts", "build_docs.mjs")
		local output = path.join(target:autogendir(), "docs", "docs_content.h")
		local files = os.files(path.join(source, "*.md"))
		table.sort(files)
		table.join2(files, {script, path.join(root, "package-lock.json")})
		depend.on_changed(function()
			local node = find_tool("node")
			assert(node, "Install Node.js and run npm ci, or configure with --docs=n.")
			assert(os.isfile(path.join(root, "node_modules", "markdown-it", "package.json")),
				"Run npm ci to build the documentation, or configure with --docs=n.")
			cprint("${color.build.target}Embedding documentation chapters")
			os.vrunv(node.program, {script, source, output})
		end, {
			files = files,
			dependfile = output .. ".d",
			changed = not os.isfile(output),
		})
	end)
else
	remove_files("src/app/server/routes/docs.cpp")
end

rule("drogon.view")
set_extensions(".csp")
before_buildcmd_file(function(target, batchcmds, sourcefile, opt)
	local ctl = path.join(target:pkg("drogon"):installdir(), "bin", "drogon_ctl")
	local output = path.join(target:autogendir(), "views")
	local generated = path.join(output, "AppViews_" .. path.basename(sourcefile) .. ".cc")
	local object = target:objectfile(generated)
	table.insert(target:objectfiles(), object)

	batchcmds:show_progress(opt.progress, "compiling view %s", sourcefile)
	batchcmds:mkdir(output)
	batchcmds:vrunv(ctl, { "create", "view", path(sourcefile), "-o", path(output), "-n", "AppViews" })
	batchcmds:compile(generated, object)
	batchcmds:add_depfiles(sourcefile, ctl)
	batchcmds:set_depmtime(os.mtime(object))
	batchcmds:set_depcache(target:dependfile(object))
end)
rule_end()

target("app_server")
set_kind("binary")
add_files("src/main.cpp")
add_rules("drogon.view")
add_packages("drogon")
add_files("views/*.csp")
if not has_config("docs") then
	remove_files("views/docs.csp")
end
add_deps("app_core", "format_cpp")
set_rundir("$(projectdir)")

target("app_tests")
set_kind("binary")
set_default(false)
add_files("tests/*.cpp", "tests/support/http_fixture.cpp")
add_includedirs("tests")
add_deps("app_core", "format_cpp")
add_packages("catch2", { components = { "main", "lib" } })
add_tests("suite", { run_timeout = 60000 })

target("app_e2e_tests")
set_kind("binary")
set_default(false)
add_files("tests/e2e/*.cpp", "tests/support/app_http.cpp")
add_includedirs("tests")
add_deps("app_core", "format_cpp")
add_packages("catch2", { components = { "main", "lib" } })
add_tests("suite", { run_timeout = 60000 })
