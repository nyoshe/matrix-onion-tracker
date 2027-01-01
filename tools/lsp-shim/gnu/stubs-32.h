/* Empty shim: the Nix clangd wrapper injects glibc include paths that clang
 * folds in even under -nostdinc. Under -m32 glibc's features.h then fails on
 * the missing 32-bit gnu/stubs-32.h. This directory is added as the first
 * -isystem in the generated compile database, so the __has_include/#include
 * probes resolve here instead; ESP32 code never uses these macros. */
