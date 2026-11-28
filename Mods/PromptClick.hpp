// Native prompt plates have two muted accent edges, rendered with the key itself.
// Read the final frame only when a click is pending. An inline Scaleform image
// can have different movie-stage and final HUD coordinates.
#pragma once
namespace prompt_click {
struct Band { int top,bottom,left,right,color; };
inline int color(const uint8_t *pixel) {
    const int mask=(pixel[0]>116?4:0)|(pixel[1]>116?2:0)|(pixel[2]>116?1:0);
    for (int c=0;c<3;++c) {
        const int goal=pixel[c]>116?153:85;
        if (std::abs(int(pixel[c])-goal)>17) return -1;
    }
    constexpr int palette[]={-1,2,1,3,0,4,5,-1};
    return palette[mask];
}
inline int hit(const uint8_t *image,int w,int h,int x,int y) {
    if(x<0||x>=w||y<0||y>=h)return 0;
    auto at=[&](int a,int b){return color(image+4*(size_t(b)*w+a));};
    Band previous{};
    previous.color=-1;
    const int radius=(std::max)(40,h/7);
    for(int row=(std::max)(0,y-radius);row<=(std::min)(h-1,y+radius);++row) {
        const int ink=at(x,row);
        if(ink<0)continue;
        Band band{row,row,x,x,ink};
        while(band.bottom+1<h && at(x,band.bottom+1)==ink)++band.bottom;
        row=band.bottom;
        const int mid=(band.top+band.bottom)/2;
        while(band.left>0 && x-band.left<2*radius && at(band.left-1,mid)==ink)--band.left;
        while(band.right+1<w && band.right-x<2*radius && at(band.right+1,mid)==ink)++band.right;
        if(band.right-band.left<5||band.bottom-band.top>radius/4)continue;
        if(previous.color>=0 && y>=previous.top && y<=band.bottom &&
            std::abs(previous.left-band.left)<=3 && std::abs(previous.right-band.right)<=3) {
            const int height=band.bottom-previous.top+1;
            const int width=band.right-band.left+1;
            if(height>=7 && width*2>=height && width<=height*2 && previous.bottom+2<band.top)
                return 4+previous.color+6*band.color;
        }
        previous=band;
    }
    return 0;
}
inline void resolve(effect_runtime *runtime,HWND hwnd) {
    auto seq=RemovePropW(hwnd,L"CoolFox.ClickRequest.1");
    if(!seq)return;
    int action=0;
    const auto point=reinterpret_cast<uintptr_t>(GetPropW(hwnd,L"CoolFox.ClickPoint.1"));
    RECT client{};
    if(point && GetForegroundWindow()==hwnd && !GetPropW(hwnd,menu_open) &&
        reinterpret_cast<uintptr_t>(GetPropW(hwnd,input_mode))==4 &&
        GetClientRect(hwnd,&client) && client.right>0 && client.bottom>0) {
        uint32_t w=0,h=0;
        runtime->get_screenshot_width_and_height(&w,&h);
        if(w && h && uint64_t(w)*h<=uint64_t(8192)*4320) {
            std::vector<uint8_t> pixels(size_t(w)*h*4);
            if(runtime->capture_screenshot(pixels.data())) {
                const auto xy=point-1;
                const int x=int((xy&65535)*w/client.right);
                const int y=int(((xy>>16)&65535)*h/client.bottom);
                action=hit(pixels.data(),int(w),int(h),x,y);
            }
        }
    }
    if(action)SetPropW(hwnd,L"CoolFox.ClickAction.1",reinterpret_cast<HANDLE>(uintptr_t(action)));
    else RemovePropW(hwnd,L"CoolFox.ClickAction.1");
    SetPropW(hwnd,L"CoolFox.ClickReply.1",seq);
}
}

