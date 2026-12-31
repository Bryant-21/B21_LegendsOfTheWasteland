
includes("lib/commonlibf4")
includes("extern/fusion-framework-fo4/xmake.lua")

local minhook = fusionframework_minhook_dir()

set_project("B21_LegendsOfTheWasteland")
set_version("4.1.0")
set_languages("c++23")
set_encodings("utf-8")
set_warnings("allextra")

add_rules("mode.debug", "mode.releasedbg")
set_defaultmode("releasedbg")

add_requires("nlohmann_json v3.12.0")
target("B21_LegendsOfTheWasteland")
    add_rules("commonlibf4.plugin", {
        name = "B21_LegendsOfTheWasteland",
        author = "B21",
        description = "Runtime support for BACUP Fallout New Vegas / Fallout 3 conversions"
    })
    set_basename("B21_LegendsOfTheWasteland")
    set_installdir("$(projectdir)")
    add_files("src/**.cpp")
    add_headerfiles("src/**.h")
    add_rules("utils.bin2c", { extensions = { ".toml" } })
    add_files("B21_LegendsOfTheWasteland.toml")
    add_includedirs("src")
    add_packages("nlohmann_json")
    fusionframework_use()
    fusionui_use()
    add_defines("COMMONLIB_RUNTIMECOUNT=3")
    add_shflags("/PDBALTPATH:B21_LegendsOfTheWasteland.pdb", { force = true })
    add_shflags("/PDBSTRIPPED:$(builddir)/B21_LegendsOfTheWasteland.stripped.pdb", { force = true })
    set_pcxxheader("src/pch.h")

    after_build(function (target)
        local plugin_dir = path.join(os.projectdir(), "F4SE/Plugins")
        os.mkdir(plugin_dir)
        os.cp(target:targetfile(), plugin_dir)
        if os.isdir(path.join(os.projectdir(), "assets/translations")) then os.cp(path.join(os.projectdir(), "assets/translations/B21_LegendsOfTheWasteland_*.txt"), plugin_dir) end
        os.cp(path.join(os.projectdir(), "B21_LegendsOfTheWasteland.toml"), plugin_dir)
        if os.isfile(target:symbolfile()) then
            os.cp(target:symbolfile(), plugin_dir)
        end
        local licenses = path.join(plugin_dir, "B21_LegendsOfTheWasteland")
        os.mkdir(licenses)
        os.cp(path.join(minhook, "LICENSE.txt"), path.join(licenses, "MinHook-LICENSE.txt"))
    end)

