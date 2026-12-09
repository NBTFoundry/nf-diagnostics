// SPDX-License-Identifier: MPL-2.0
/* Texts in NBT Manager's seven languages: the catalog in text/ (src/text.hpp,
 * the SDK's tools/ui_text.py) and how this application fills them. */
#ifndef NF_DIAGNOSTICS_I18N_HPP
#define NF_DIAGNOSTICS_I18N_HPP

#include <stddef.h>

#include "text.hpp"

namespace diagnostics {

/* "en", "fr"... : the language shown (nbt::ui::set_language). */
const char* ui_language();
/* `one` for a count of 1, else `many`. */
TextId plural(unsigned long count, TextId one, TextId many);
/* `text` with {1} and {2} filled; "..." when it does not fit `size`, cut at
 * a whole character. */
void put(char* out, size_t size, const char* text, const char* a = NULL, const char* b = NULL);
/* The same with numbers. */
void put_number(char* out, size_t size, const char* text, long a);
void put_numbers(char* out, size_t size, const char* text, long a, long b);
/* snprintf for what no language changes (codes, names); "..." when it does
 * not fit, cut at a whole character. */
void putf(char* out, size_t size, const char* format, ...) __attribute__((format(printf, 3, 4)));
/* `text` copied into `out`, "..." when it does not fit. */
void fit(char* out, size_t size, const char* text);

}  // namespace diagnostics

#endif
