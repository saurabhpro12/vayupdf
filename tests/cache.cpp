#include "../src/pdf/document.hpp"
#include "../src/cache/tiles.hpp"
int main() {
    vayu::TileCache cache;cache.limit(128);
    vayu::TileKey a{},b{},c{}; std::get<1>(b)=1;std::get<1>(c)=2;
    cache.put(a,std::vector<unsigned char>(64,1));
    cache.put(b,std::vector<unsigned char>(64,2));
    if(!cache.lookup(a)) return 1;
    cache.put(c,std::vector<unsigned char>(64,3));
    if(cache.lookup(b) || !cache.lookup(a) || !cache.lookup(c)) return 2;
    cache.limit(32);
    if(cache.lookup(a) || cache.lookup(c)) return 3;
    cache.put(a,std::vector<unsigned char>(64,1));
    if(cache.lookup(a)) return 4;
    cache.put(a,std::vector<unsigned char>(16,1));cache.forget(nullptr);
    return cache.lookup(a)?5:0;
}
