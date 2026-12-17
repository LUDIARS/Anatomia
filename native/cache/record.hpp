#pragma once
#include <algorithm>
#include <openssl/asn1.h>
#include <string>
#include <string_view>

namespace anatomia::cache::detail {
// Bounded reader for the flat Node cache schemas. No nested objects.
struct Record {
    std::string_view rest;
    void space() { rest.remove_prefix(std::min(rest.size(),rest.find_first_not_of(" \t\r\n"))); }
    bool take(char c) {
        space();
        if (!rest.starts_with(c)) return false;
        rest.remove_prefix(1);
        return true;
    }
    bool end() { space(); return rest.empty(); }
    bool text(std::string& out) {
        if (!take('"')) return false;
        while (!rest.empty()) {
            if (rest.front()=='"') {rest.remove_prefix(1);return true;}
            if (rest.front()=='\\') {
                rest.remove_prefix(1);
                if (rest.empty()) return false;
                constexpr std::string_view codes=R"("\/bfnrt)";
                auto pos=codes.find(rest.front());
                if (pos==codes.npos) return false;
                out += "\"\\/\b\f\n\r\t"[pos];
                rest.remove_prefix(1);
            } else {
                unsigned long code{};
                auto data=reinterpret_cast<const unsigned char*>(rest.data());
                int n=UTF8_getc(data,static_cast<int>(rest.size()),&code);
                if (n<=0 || code<32 || code>0x10ffff || (code>=0xd800 && code<=0xdfff)) return false;
                out.append(rest.substr(0,n));
                rest.remove_prefix(n);
            }
        }
        return false;
    }
};
}
