// @spec 決定的検出のカタカナ語照合
#include "supply/katakana_latin.hpp"

#include <algorithm>
#include <array>
#include <utility>

namespace anatomia::supply {
namespace {
using Entry = std::pair<std::string_view, std::string_view>;

// Longest first, so that a longer word is matched before its prefix. Words of the same length
// keep the order of the table. Every character takes three bytes, so bytes compare like units.
constexpr auto kEntries = [] {
    std::array entries{
        Entry{"デモ", "demo"},
        Entry{"サンプル", "sample"},
        Entry{"シェーダ", "shader"},
        Entry{"テクスチャ", "texture"},
        Entry{"レンダ", "render"},
        Entry{"レンダリング", "render"},
        Entry{"キャッシュ", "cache"},
        Entry{"レイヤ", "layer"},
        Entry{"レイヤー", "layer"},
        Entry{"シーン", "scene"},
        Entry{"マテリアル", "material"},
        Entry{"パレット", "palette"},
        Entry{"ドメイン", "domain"},
        Entry{"モジュール", "module"},
        Entry{"グラフ", "graph"},
        Entry{"ゲート", "gate"},
        Entry{"ビュー", "view"},
        Entry{"スクリーン", "screen"},
        Entry{"メッシュ", "mesh"},
        Entry{"アニメーション", "animation"},
        Entry{"フィルタ", "filter"},
        Entry{"バッファ", "buffer"},
        Entry{"パイプライン", "pipeline"},
        Entry{"プラグイン", "plugin"},
        Entry{"テスト", "test"},
        Entry{"レビュー", "review"},
        Entry{"インデックス", "index"},
        Entry{"エクスポート", "export"},
        Entry{"インポート", "import"},
    };
    // An insertion sort is stable and usable in a constant expression.
    for (std::size_t i = 1; i < entries.size(); ++i)
        for (auto j = i; j > 0 && entries[j].first.size() > entries[j - 1].first.size(); --j)
            std::swap(entries[j], entries[j - 1]);
    return entries;
}();
} // namespace

std::vector<std::string> latin_tokens_for_katakana(std::string_view text) {
    std::vector<std::string> tokens;
    for (const auto& [katakana, latin] : kEntries)
        if (text.contains(katakana) && !std::ranges::contains(tokens, latin))
            tokens.emplace_back(latin);
    return tokens;
}
} // namespace anatomia::supply
