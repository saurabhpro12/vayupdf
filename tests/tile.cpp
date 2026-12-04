#include "../src/rendering/worker.hpp"
#include <chrono>
#include <thread>
int wmain(int argc,wchar_t** argv) {
    if(argc==6 && wcscmp(argv[1],L"--tile-worker")==0) {
        HANDLE h[4]{};
        for(int i=0;i<4;++i) h[i]=reinterpret_cast<HANDLE>(_wcstoui64(argv[2+i],nullptr,10));
        return vayu::runTileWorker(h[0],h[1],h[2],h[3]);
    }
    if(argc!=2) return 2;
    vayu::Worker worker(argv[1]);
    if(!worker.live()) return 3;
    worker.submit({0,64,64,0,0,0});
    auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(15);
    while(worker.live() && std::chrono::steady_clock::now()<deadline) {
        vayu::TileRequest request{};std::vector<unsigned char> data;
        if(worker.collect(request,data)) return data.size()==64*64*4 && data[0]==255 && data[(32*64+32)*4]==0 ? 0 : 4;
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    return 5;
}
