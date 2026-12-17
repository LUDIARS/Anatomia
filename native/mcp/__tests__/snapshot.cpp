#include "../snapshot.hpp"
#include "../../dag/merkle.hpp"
#include "../../dag/source.hpp"
#include <iostream>

int main(int argc,char** argv) {
    using namespace anatomia;
    if (argc!=4) return 2;
    const std::string source=argv[1];
    auto unit=dag::anchor_verify_unit(source,"src/cache/a.cpp");
    if (!unit) return 2;
    std::vector<std::optional<std::string>> ids;
    for (const auto& fn:*unit) ids.emplace_back(fn.anchors.id);
    auto file=dag::file_hash(ids);
    if (!file) return 2;
    std::vector<std::optional<std::string>> files{*file};
    auto merkle=dag::repo_hash(files);
    if (!merkle) return 2;
    std::string bytes(std::istreambuf_iterator<char>{std::cin},{});
    bool match=mcp::matches_snapshot_counts(bytes,{argv[2],argv[3],*merkle,1,unit->size()});
    std::cout<<(match?"matched":"rebuilt")<<" 1 "<<unit->size()<<"\n";
}
