// SPDX-FileCopyrightText: 2026-2027 Windows fork contributors
// SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
// Position just the newly received item using Explorer's desktop view.
// Never toggle auto-arrangement, change selection or send ListView messages.
#include <windows.h>
#include <shlobj.h>
#include <shlguid.h>
#include <exdisp.h>
#include <servprov.h>
#include <wrl/client.h>
#include <cwchar>
#include <algorithm>
#include <cstdlib>
#include <vector>
using Microsoft::WRL::ComPtr;

static HRESULT desktopView(ComPtr<IShellView> &view)
{
  ComPtr<IShellWindows> windows;
  auto hr=CoCreateInstance(CLSID_ShellWindows,nullptr,CLSCTX_LOCAL_SERVER,IID_PPV_ARGS(&windows));
  if(FAILED(hr))return hr;
  VARIANT location={},empty={};
  location.vt=VT_I4;
  location.lVal=CSIDL_DESKTOP;
  long window=0;
  ComPtr<IDispatch> dispatch;
  hr=windows->FindWindowSW(&location,&empty,SWC_DESKTOP,&window,SWFO_NEEDDISPATCH,&dispatch);
  if(FAILED(hr)||!dispatch)return E_FAIL;
  ComPtr<IServiceProvider> service;
  if(FAILED(dispatch.As(&service)))return E_FAIL;
  ComPtr<IShellBrowser> browser;
  hr=service->QueryService(SID_STopLevelBrowser,IID_PPV_ARGS(&browser));
  if(FAILED(hr))return hr;
  return browser->QueryActiveShellView(&view);
}

static int placeOne(const wchar_t *name,POINT screen)
{
  ComPtr<IShellView> view;
  if(FAILED(desktopView(view)))return -1;
  ComPtr<IFolderView> folder;
  if(FAILED(view.As(&folder)))return -1;
  if(folder->GetAutoArrange()!=S_FALSE)return 0;
  if(!name||!*name)return 2; // non-mutating capability check
  if(wcspbrk(name,L"\\/:")||!wcscmp(name,L".")||!wcscmp(name,L".."))return -1;
  HWND hwnd=nullptr;
  if(FAILED(view->GetWindow(&hwnd))||!hwnd)return -1;
  HWND list=FindWindowExW(hwnd,nullptr,L"SysListView32",nullptr);
  if(list)hwnd=list; // coordinate conversion only
  MONITORINFO mon={sizeof(mon)};
  if(!GetMonitorInfoW(MonitorFromPoint(screen,MONITOR_DEFAULTTONULL),&mon))return -1;
  RECT work=mon.rcWork;
  MapWindowPoints(HWND_DESKTOP,hwnd,reinterpret_cast<POINT*>(&work),2);
  if(!ScreenToClient(hwnd,&screen))return -1;
  ComPtr<IShellFolder> root;
  if(FAILED(folder->GetFolder(IID_PPV_ARGS(&root))))return -1;
  PIDLIST_RELATIVE pidl=nullptr;
  if(FAILED(root->ParseDisplayName(nullptr,nullptr,const_cast<wchar_t*>(name),nullptr,&pidl,nullptr))||!pidl)return -2;
  struct FreeID {PIDLIST_RELATIVE id; ~FreeID(){CoTaskMemFree(id);}} release{pidl};
  if(!ILIsEmpty(ILNext(pidl)))return -1;
  PCUITEMID_CHILD item=reinterpret_cast<PCUITEMID_CHILD>(pidl);
  POINT original{},step{};
  if(FAILED(folder->GetItemPosition(item,&original)))return -2;
  if(FAILED(folder->GetSpacing(&step))||step.x<24||step.y<24)return -1;
  if(work.right-work.left<step.x||work.bottom-work.top<step.y)return -1;
  ComPtr<IEnumIDList> all;
  if(FAILED(folder->Items(SVGIO_ALLVIEW,IID_PPV_ARGS(&all)))||!all)return -1;
  PITEMID_CHILD pid=nullptr;
  std::vector<POINT> occupied;
  while(all->Next(1,&pid,nullptr)==S_OK){
    POINT pt{};
    if(!ILIsEqual(pid,item)&&SUCCEEDED(folder->GetItemPosition(pid,&pt)))occupied.push_back(pt);
    CoTaskMemFree(pid);pid=nullptr;
  }
  long cx=std::clamp(screen.x-step.x/3,work.left,work.right-step.x);
  long cy=std::clamp(screen.y-step.y/4,work.top,work.bottom-step.y);
  POINT point{};
  for(int radius=0;radius<=5;++radius){
    for(int dy=-radius;dy<=radius;++dy)for(int dx=-radius;dx<=radius;++dx){
      if(abs(dx)!=radius&&abs(dy)!=radius)continue;
      point={cx+dx*step.x,cy+dy*step.y};
      if(point.x<work.left||point.y<work.top||point.x+step.x>work.right||point.y+step.y>work.bottom)continue;
      bool free=true;
      for(const auto &p:occupied){
        if(labs(p.x-point.x)*10<step.x*9 && labs(p.y-point.y)*10<step.y*9){free=false;break;}
      }
      if(!free)continue;
      return SUCCEEDED(folder->SelectAndPositionItems(1,&item,&point,
          SVSI_POSITIONITEM|SVSI_NOTAKEFOCUS|SVSI_NOSTATECHANGE))?1:-1;
    }
  }
  return 0;
}

extern "C" __declspec(dllexport) int __cdecl BridgeDesktopPoint(const wchar_t *name,int x,int y)
{
  try{return placeOne(name,{x,y});}catch(...){return -1;}
}
