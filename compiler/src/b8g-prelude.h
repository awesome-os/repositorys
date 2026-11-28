/* SPDX-License-Identifier: BSD-3-Clause */
/*
 * compiler/src/b8g-prelude.h - Central C11 host prelude for AwesomeOs compilers.
 *
 * Eliminates duplicated `_CRT_SECURE_NO_WARNINGS` and stdlib `#include` lists
 * across `compiler/b8g-cc/` and `compiler/holo-compiler/src/`.
 */
#ifndef COMPILER_SRC_B8G_PRELUDE_H
#define COMPILER_SRC_B8G_PRELUDE_H

#if defined(_WIN32) && !defined(_CRT_SECURE_NO_WARNINGS)
#define _CRT_SECURE_NO_WARNINGS
#endif

#include <ctype.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#endif /* COMPILER_SRC_B8G_PRELUDE_H */
