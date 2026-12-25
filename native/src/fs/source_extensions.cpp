#include "fs/source_extensions.hpp"

namespace anatomia::fs {

const ExtensionSet& cpp_source_exts() {
    static const ExtensionSet extensions{".c", ".cc", ".cpp", ".cxx", ".h", ".hh", ".hpp", ".hxx"};
    return extensions;
}

const ExtensionSet& ts_family_exts() {
    static const ExtensionSet extensions{".js", ".jsx", ".mjs", ".cjs",
                                         ".ts", ".tsx", ".mts", ".cts"};
    return extensions;
}

const ExtensionSet& analyzed_source_exts() {
    static const auto extensions = [] {
        auto result = cpp_source_exts();
        result.add(".cs");
        for (const auto& ext : ts_family_exts()) result.add(ext);
        return result;
    }();
    return extensions;
}

const ExtensionSet& profile_source_exts() {
    static const auto extensions = [] {
        auto result = analyzed_source_exts();
        result.add(".java");
        result.add(".go");
        return result;
    }();
    return extensions;
}

const ExtensionSet& fingerprint_source_exts() {
    static const auto extensions = [] {
        auto result = profile_source_exts();
        result.add(".md");
        return result;
    }();
    return extensions;
}

} // namespace anatomia::fs
