#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <cstdio>
#include <vector>
#include <cstdint>
#include <cstring>
int main(int,char**){ SDL_Init(SDL_INIT_VIDEO); SDL_Window*w; SDL_Renderer*r; if(!SDL_CreateWindowAndRenderer("bench",2400,1800,SDL_WINDOW_HIDDEN,&w,&r)){printf("%s\n",SDL_GetError());return 1;} SDL_SetRenderVSync(r,0); printf("renderer %s\n",SDL_GetRendererName(r));
 for(int s:{2,3,4}){ const int W=640*s,H=480*s; SDL_Texture*t=SDL_CreateTexture(r,SDL_PIXELFORMAT_XRGB8888,SDL_TEXTUREACCESS_STREAMING,W,H); SDL_SetTextureScaleMode(t,SDL_SCALEMODE_LINEAR); std::vector<uint32_t> a(W*H,0x12345678),b(W*H),c(W*H); uint32_t gain[256]; for(int i=0;i<256;i++)gain[i]=i; const int N=60; double f=1e3/SDL_GetPerformanceFrequency();
  auto q=SDL_GetPerformanceCounter(); for(int i=0;i<N;i++){memcpy(b.data(),a.data(),a.size()*4);a[i]=i;} double cp=(SDL_GetPerformanceCounter()-q)*f/N;
  q=SDL_GetPerformanceCounter(); for(int i=0;i<N;i++){ for(size_t k=0;k<a.size();k++){uint32_t v=a[k],g=gain[v>>24]+i; c[k]=((((v&0xff00ff)*g)>>8)&0xff00ff)|((((v&0xff00)*g)>>8)&0xff00);} } double fd=(SDL_GetPerformanceCounter()-q)*f/N;
  SDL_Surface*rd=nullptr; q=SDL_GetPerformanceCounter(); for(int i=0;i<N;i++){ b[i]=i; SDL_UpdateTexture(t,nullptr,b.data(),W*4); SDL_RenderClear(r); SDL_RenderTexture(r,t,nullptr,nullptr); if(i==N-1) rd=SDL_RenderReadPixels(r,nullptr); SDL_RenderPresent(r);} double up=(SDL_GetPerformanceCounter()-q)*f/N;
  printf("x%d %dx%d: copy %.2f ms, fade %.2f ms, upload+draw+present %.2f ms (%u)\n",s,W,H,cp,fd,up,c[5]); SDL_DestroySurface(rd); SDL_DestroyTexture(t);} return 0;}
