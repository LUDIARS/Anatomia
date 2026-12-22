#define REVIEW_UNIT
#include "review.cpp"
int main(int argc,char** argv) try {
    using namespace review;
    require(argc==5);
    const auto e=collect({argv[1],argv[2],false});
    require(e.merge==argv[3] && e.head==argv[4]);
    require(e.changed.size()==1 && e.changed.front().fn.normalized.name=="same" &&
            e.changed.front().fn.anchors.id=="66ddeb66bfc5403c");
    require(e.added.size()==1 && e.added.front().fn.normalized.name=="caller");
    require(e.removed.size()==1 && e.removed.front().fn.normalized.name=="gone");
    require(e.rows.size()==2 && e.maximum==2 && e.average==1.5 && e.score==89);
    require(std::ranges::any_of(e.rows,[](const Metric& m){
        return m.key=="51f4a579731bc74ec8dc570f5fa4f844f5470ccf1b21be4b0d9e868e058cb9ba" && m.value==1;
    }));
    require(!gate(false,1).pass && gate(false,1).would_block && !gate(false,1).blocking);
    require(verdict(false,1,1)==0 && verdict(true,1,0)==1 && verdict(true,0,1)==1 &&
            verdict(true,0,0)==0 && verdict(false,{},0)==2 && verdict(true,0,{})==2);
    std::cout<<"PASS merge-base, added/changed/removed, complexity 2/1.5/2/89, gate policy\n";
    return 0;
} catch (...) {return 1;}
