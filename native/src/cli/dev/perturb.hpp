#pragma once

#include <optional>
#include <string>

// Edits of one C++ definition for the hash measurement. No value: the edit does not apply.
namespace anatomia::cli::dev::perturb {

// Same meaning: collapse blanks. This also reaches into string literals, see has_wide_string.
[[nodiscard]] std::optional<std::u16string> reformat(const std::u16string& definition);
// Same meaning: a comment right inside the body.
[[nodiscard]] std::optional<std::u16string> insert_comment(const std::u16string& definition);
// Same meaning: rename one local variable, but no field and no callee of that name.
[[nodiscard]] std::optional<std::u16string> rename_local(const std::u16string& definition);
// Another meaning: a new first statement.
[[nodiscard]] std::optional<std::u16string> add_statement(const std::u16string& definition);

// Does a string literal hold several blanks in a row, which reformat changes?
[[nodiscard]] bool has_wide_string(const std::u16string& definition);

} // namespace anatomia::cli::dev::perturb
