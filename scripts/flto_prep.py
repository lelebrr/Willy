Import("env")

# The Arduino ESP32 framework injects -fno-lto into LINKFLAGS to prevent LTO
# at link time. Remove it so GCC can perform whole-program LTO optimization
# across all LTO IR objects (user code + framework Arduino source).
# Prebuilt ESP-IDF archives (libfreertos.a etc.) are regular objects and
# participate in LTO linking transparently.
flags = [f for f in env.get("LINKFLAGS", []) if f != "-fno-lto"]
# Removing -fno-lto is not enough: the g++ driver only runs a whole-program LTO
# link (engaging the plugin and honoring -u app_main) when -flto is on the link
# line too. Without it the slim LTO objects aren't fully processed and app_main
# (pulled only from the prebuilt freertos archive) ends up undefined.
# -ffat-lto-objects is the missing piece: it makes every object carry a full real
# ELF symbol table (not just LTO bytecode), so app_main stays resolvable from the
# non-LTO freertos archive and survives LTO partitioning. Must match build_flags.
for f in ("-flto", "-ffat-lto-objects"):
    if f not in flags:
        flags.append(f)
env.Replace(LINKFLAGS=flags)

# Use the LTO-plugin-aware archiver/indexer so static libraries (notably
# libFrameworkArduino.a, which holds main.cpp's app_main) get a correct LTO
# symbol index. Plain ar/ranlib mis-resolve slim LTO members and app_main ends
# up dropped at link ("undefined reference to app_main").
env.Replace(AR="xtensa-esp-elf-gcc-ar", RANLIB="xtensa-esp-elf-gcc-ranlib")
