#pragma once
struct Rate { virtual int apply(int price) const = 0; };
struct Sale : Rate {
    int apply(int price) const override { return price / 2; }
};
