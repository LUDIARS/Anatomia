#pragma once

#include <lapilli/ordered.hpp>

#include <string>

namespace anatomia::fs {

using ExtensionSet = lapilli::OrderedSet<std::string>;

/** Lower-case extensions, including their leading dots, in the Node sets' insertion order. */
[[nodiscard]] const ExtensionSet& cpp_source_exts();
[[nodiscard]] const ExtensionSet& ts_family_exts();
[[nodiscard]] const ExtensionSet& analyzed_source_exts();
/** Includes Java and Go even without a parser. */
[[nodiscard]] const ExtensionSet& profile_source_exts();
/** Markdown can affect specification links. */
[[nodiscard]] const ExtensionSet& fingerprint_source_exts();

} // namespace anatomia::fs
