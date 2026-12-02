// SPDX-License-Identifier: MPL-2.0
#ifndef NF_DIAGNOSTICS_I18N_HPP
#define NF_DIAGNOSTICS_I18N_HPP
#include <stddef.h>
namespace diagnostics {
// UI-thread language, independent of whether translated fault data exists.
void set_language(const char* code);
const char* ui_language();
const char* tr(const char* english);
const char* trn(const char* one, const char* many, unsigned count);
// Bounded formatting; truncation preserves UTF-8 and ends with an ellipsis.
void format_text(char* out, size_t size, const char* format, ...);
}  // namespace diagnostics
#endif
