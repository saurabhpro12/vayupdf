#pragma once
#include <list>
#include <map>
#include <tuple>
#include <vector>
#include <cstdint>
namespace vayu {
using TileKey=std::tuple<const Document*,int,int,int,int,int,int>;
class TileCache {
    using Entry=std::pair<TileKey,std::vector<unsigned char>>;
    std::list<Entry> order_;
    std::map<TileKey,decltype(order_)::iterator> index_;
    size_t bytes_=0,limit_=64u<<20;
    void trim() {
        while(bytes_>limit_ && !order_.empty()) {
            auto& e=order_.back(); bytes_-=e.second.size();index_.erase(e.first);order_.pop_back();
        }
    }
public:
    void limit(size_t bytes) {limit_=bytes;trim();}
    void forget(const Document* doc) {
        for(auto i=order_.begin();i!=order_.end();) {
            if(std::get<0>(i->first)!=doc) {++i;continue;}
            bytes_-=i->second.size(); index_.erase(i->first);i=order_.erase(i);
        }
    }
    const unsigned char* lookup(const TileKey& key) {
        auto i=index_.find(key); if(i==index_.end()) return nullptr;
        order_.splice(order_.begin(),order_,i->second);
        return i->second->second.data();
    }
    void put(const TileKey& key,std::vector<unsigned char> data) {
        if(data.size()>limit_ || index_.contains(key)) return;
        order_.emplace_front(key,std::move(data));
        try { index_.emplace(key,order_.begin()); }
        catch(...) {order_.pop_front();throw;}
        bytes_+=order_.front().second.size();trim();
    }
};
}
