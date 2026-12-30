// NOLINTBEGIN(bugprone-suspicious-missing-comma)
#include <errno.h>
#include <stdbool.h>
#include <stdlib.h>

#define BUILD "build/"
#define SRC   "src/"

#define NOB_IMPLEMENTATION
#define NOB_REBUILD_URSELF(binary_path, source_path) "clang", "-o", binary_path, source_path
#include "vendor/tsoding/nob.h/nob.h"
#undef NOB_IMPLEMENTATION

void build_lexer();
void build_optiz();
void build_tests();
void run_tests(int argc, char** argv);

int main(int argc, char** argv) {
    GO_REBUILD_URSELF(argc, argv);

    bool test = argc > 1 && strcmp(argv[1], "test") == 0;
    if (argc > 1 && !test) {
        nob_log(ERROR, "Usage: %s [test [GoogleTest options...]]", argv[0]);
        return 1;
    }
    if (!mkdir_if_not_exists(BUILD))
        return 1;

    build_lexer();
    build_optiz();
    if (test) {
        build_tests();
        run_tests(argc - 2, argv + 2);
    }

    return 0;
}

void build_lexer() {
    const char* inputs[] = {
        SRC "lexer.l"
    };

    int need_rebuild = needs_rebuild(BUILD "lexer.cpp", inputs, ARRAY_LEN(inputs));
    if (need_rebuild < 0)
        exit(1);
    if (!need_rebuild)
        return;

    Cmd cmd = { 0 };
    cmd_append(&cmd, "flex", "-o", BUILD "lexer.cpp", SRC "lexer.l");

    if (!cmd_run(&cmd))
        exit(1);
    cmd_free(cmd);
}

bool dependencies_changed(const char* object, const char* depfile);

Cmd read_flags(const char* path) {
    Cmd cmd              = { 0 };
    String_Builder flags = { 0 };
    if (!read_entire_file(path, &flags))
        exit(1);
    sb_append_null(&flags);

    // llvm-config emits whitespace-separated compiler and linker options.
    for (char* flag = strtok(flags.items, " \t\r\n"); flag; flag = strtok(NULL, " \t\r\n")) {
        // Suppress warnings from LLVM headers while retaining project warnings.
        if (strncmp(flag, "-I", 2) == 0) {
            cmd_append(&cmd, "-isystem");
            if (flag[2])
                cmd_append(&cmd, temp_strdup(flag + 2));
        } else {
            cmd_append(&cmd, temp_strdup(flag));
        }
    }
    sb_free(flags);
    return cmd;
}

Cmd llvm_flags() {
    Cmd cmd = { 0 };
    cmd_append(&cmd, "llvm-config", "--cxxflags", "--ldflags", "--system-libs", "--libs", "core");
    if (!cmd_run(&cmd, .stdout_path = BUILD "llvm-flags.txt"))
        exit(1);
    cmd_free(cmd);
    return read_flags(BUILD "llvm-flags.txt");
}

void append_compile_flags(Cmd* cmd, Cmd flags) {
    for (size_t i = 0; i < flags.count; ++i) {
        const char* flag = flags.items[i];
        if (strncmp(flag, "-l", 2) == 0 || strncmp(flag, "-L", 2) == 0 || strncmp(flag, "-Wl,", 4) == 0)
            continue;
        cmd_append(cmd, flag);
    }
}

void build_target(const char* output, const char* object_dir, const char* const* sources, size_t source_count, Cmd extra_flags, bool strict_warnings) {
    if (!mkdir_if_not_exists(object_dir))
        exit(1);
    size_t jobs         = 0;
    const char* setting = getenv("NOB_JOBS");
    if (setting) {
        char* end;
        errno                    = 0;
        unsigned long long value = strtoull(setting, &end, 10);
        if (!isdigit((unsigned char)setting[0]) || *end || errno || value == 0 || value > SIZE_MAX) {
            nob_log(ERROR, "NOB_JOBS must be a positive integer");
            exit(1);
        }
        jobs = value;
    }

    Cmd flags    = { 0 };
    Cmd objects  = { 0 };
    Cmd cmd      = { 0 };
    Procs procs  = { 0 };
    bool success = true;
    bool link    = needs_rebuild1(output, "nob");

    for (size_t i = 0; i < source_count; ++i) {
        // Preserve the full source path in a flat filename to avoid collisions.
        char* name = temp_strdup(sources[i]);
        for (char* p = name; *p; ++p) {
            if (*p == '/')
                *p = '!';
        }
        const char* object = temp_sprintf("%s/%s.o", object_dir, name);
        const char* deps   = temp_sprintf("%s.d", object);
        cmd_append(&objects, object);

        if (needs_rebuild1(object, "nob") || needs_rebuild1(object, sources[i]) || dependencies_changed(object, deps)) {
            if (!flags.items)
                flags = llvm_flags();
            cmd_append(&cmd, "clang++");
            append_compile_flags(&cmd, flags);
            cmd_append(&cmd, "-std=c++23", "-Wall", "-Wextra", "-fno-exceptions", "-I" SRC "include");
            if (strict_warnings)
                cmd_append(&cmd, "-Werror");
            append_compile_flags(&cmd, extra_flags);
            cmd_append(&cmd, "-MMD", "-MF", deps, "-MT", "dependencies");
            cmd_append(&cmd, "-c", sources[i], "-o", object);

            if (!cmd_run(&cmd, .async = &procs, .max_procs = jobs)) {
                success = false;
                break;
            }
            link = true;
        }
        if (!link && needs_rebuild1(output, object))
            link = true;
    }

    success = procs_wait(procs) && success;
    da_free(procs);
    if (!success)
        exit(1);

    if (link) {
        if (!flags.items)
            flags = llvm_flags();
        cmd_append(&cmd, "clang++");
        cmd_append(&cmd, "-std=c++23", "-Wall", "-Wextra", "-fno-exceptions", "-I" SRC "include");
        da_append_many(&cmd, objects.items, objects.count);
        da_append_many(&cmd, flags.items, flags.count);
        da_append_many(&cmd, extra_flags.items, extra_flags.count);
        cmd_append(&cmd, "-std=c++23");
        cmd_append(&cmd, "-o", output);
        if (!cmd_run(&cmd))
            exit(1);
    }

    cmd_free(cmd);
    cmd_free(objects);
    cmd_free(flags);
}

void build_optiz() {
    const char* srcs[] = {
        SRC "main.cpp",
        SRC "compiler_options.cpp",
        SRC "ast_printer.cpp",
        SRC "codegen.cpp",
        SRC "parser.cpp",
        SRC "typecheck.cpp",
        BUILD "lexer.cpp"
    };

    build_target(BUILD "optiz", BUILD "obj", srcs, ARRAY_LEN(srcs), (Cmd){ 0 }, true);
}

void build_tests() {
    const char* sources[] = {
        "tests/ast.cpp",
        "tests/token.cpp",
        "tests/typecheck.cpp",
        "tests/compiler.cpp",
        SRC "ast_printer.cpp",
        SRC "parser.cpp",
        SRC "typecheck.cpp",
        BUILD "lexer.cpp"
    };
    Cmd cmd = { 0 };
    cmd_append(&cmd, "pkg-config", "--cflags", "--libs", "gtest_main");
    if (!cmd_run(&cmd, .stdout_path = BUILD "gtest-flags.txt")) {
        nob_log(ERROR, "Tests require GoogleTest and pkg-config (pkg-config gtest_main).");
        exit(1);
    }
    cmd_free(cmd);
    Cmd flags = read_flags(BUILD "gtest-flags.txt");
    cmd_append(&flags, "-UNDEBUG");
    build_target(BUILD "tests", BUILD "test-obj", sources, ARRAY_LEN(sources), flags, false);
    --flags.count;
    cmd_append(&flags, "-O2", "-DNDEBUG");
    build_target(BUILD "tests-release", BUILD "test-release-obj", sources, ARRAY_LEN(sources), flags, false);
    cmd_free(flags);
}

void run_tests(int argc, char** argv) {
    const char* binaries[] = { BUILD "tests", BUILD "tests-release" };
    Cmd cmd                = { 0 };
    bool success           = true;
    for (size_t i = 0; i < ARRAY_LEN(binaries); ++i) {
        cmd_append(&cmd, binaries[i]);
        for (int j = 0; j < argc; ++j)
            cmd_append(&cmd, argv[j]);
        // Run both configurations even if the first reports a failing test.
        if (!cmd_run(&cmd))
            success = false;
    }
    cmd_free(cmd);
    if (!success)
        exit(1);
}

bool dependencies_changed(const char* object, const char* depfile) {
    if (!file_exists(depfile))
        return true;

    String_Builder deps = { 0 };
    if (!read_entire_file(depfile, &deps))
        exit(1);
    // -MT dependencies gives every depfile a simple, fixed target.
    char* colon = NULL;
    for (size_t i = 0; i < deps.count; ++i) {
        if (deps.items[i] == ':') {
            colon = &deps.items[i];
            break;
        }
    }
    if (!colon) {
        sb_free(deps);
        return true;
    }

    bool changed        = false;
    size_t count        = 0;
    String_Builder path = { 0 };
    for (size_t i = (size_t)(colon - deps.items) + 1; i < deps.count;) {
        char ch = deps.items[i++];
        if (ch == '\\' && i < deps.count) {
            ch = deps.items[i++];
            if (ch == '\n')
                continue;
            if (ch == '\r' && i < deps.count && deps.items[i] == '\n') {
                ++i;
                continue;
            }
            sb_append_buf(&path, &ch, 1);
        } else if (isspace((unsigned char)ch)) {
            if (!path.count)
                continue;
            sb_append_null(&path);
            ++count;
            if (needs_rebuild1(object, path.items) != 0)
                changed = true;
            path.count = 0;
        } else {
            // Make escapes dollar signs by doubling them.
            if (ch == '$' && i < deps.count && deps.items[i] == '$')
                ++i;
            sb_append_buf(&path, &ch, 1);
        }
    }
    if (path.count) {
        sb_append_null(&path);
        ++count;
        if (needs_rebuild1(object, path.items) != 0)
            changed = true;
    }
    sb_free(path);
    sb_free(deps);
    return changed || count == 0;
}

// NOLINTEND(bugprone-suspicious-missing-comma)
