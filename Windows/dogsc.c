#define UNICODE
#define _UNICODE
#define COBJMACROS
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shlobj.h>
#include <shellapi.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <stdio.h>
#include "camera.h"

#define TRY(call) do { hr=(call); if(FAILED(hr)) goto done; } while(0)
static IMFSinkWriter *writer;
static DWORD stream;
static RECT region;
static int ox,oy;
static int sw,sh,w,h;
static HDC screen,dc;
static HBITMAP bitmap;
static HGDIOBJ original;
static void *pixels;
static WCHAR file[MAX_PATH],folder[MAX_PATH];
static HWND mainWin,record,zoom,status;
static BOOL active,autoZoom,hotkey,pressed;
static ULONGLONG started;
static LONGLONG lastClick;
static POINT focus;

static HWND micBox;
#include "microphone.h"

static HRESULT configure(BOOL output){
    IMFMediaType *type=NULL;
    HRESULT hr;
    TRY(MFCreateMediaType(&type));
    TRY(IMFMediaType_SetGUID(type,&MF_MT_MAJOR_TYPE,&MFMediaType_Video));
    TRY(IMFMediaType_SetGUID(type,&MF_MT_SUBTYPE,output?&MFVideoFormat_H264:&MFVideoFormat_RGB32));
    TRY(IMFMediaType_SetUINT32(type,&MF_MT_INTERLACE_MODE,MFVideoInterlace_Progressive));
    TRY(IMFMediaType_SetUINT64(type,&MF_MT_FRAME_SIZE,((UINT64)w<<32)|h));
    TRY(IMFMediaType_SetUINT64(type,&MF_MT_FRAME_RATE,((UINT64)30<<32)|1));
    TRY(IMFMediaType_SetUINT64(type,&MF_MT_PIXEL_ASPECT_RATIO,((UINT64)1<<32)|1));
    if(output){
        TRY(IMFMediaType_SetUINT32(type,&MF_MT_AVG_BITRATE,8000000));
        TRY(IMFSinkWriter_AddStream(writer,type,&stream));
    }else{
        TRY(IMFSinkWriter_SetInputMediaType(writer,stream,type,NULL));
    }
done:
    if(type) IMFMediaType_Release(type);
    return hr;
}

static HRESULT frame(LONGLONG ms){
    CURSORINFO cur={.cbSize=sizeof(cur)};
    BOOL visible=GetCursorInfo(&cur) && (cur.flags&CURSOR_SHOWING);
    BOOL down=((GetAsyncKeyState(VK_LBUTTON)|GetAsyncKeyState(VK_RBUTTON))&0x8000)!=0;
    POINT p={cur.ptScreenPos.x-ox,cur.ptScreenPos.y-oy};
    if(autoZoom && visible && down && !pressed && p.x>=0 && p.x<sw && p.y>=0 && p.y<sh){
        focus=p;
        lastClick=ms;
    }
    pressed=down;
    Crop c=camera(sw,sh,focus.x,focus.y,ms-lastClick);
    if(!StretchBlt(dc,0,0,w,h,screen,ox+c.x,oy+c.y,c.w,c.h,SRCCOPY|CAPTUREBLT))return E_FAIL;
    if(visible){
        ICONINFO info;
        if(GetIconInfo(cur.hCursor,&info)){
            int size=GetSystemMetrics(SM_CXCURSOR);
            DrawIconEx(dc,MulDiv(p.x-(int)info.xHotspot-c.x,w,c.w),
                MulDiv(p.y-(int)info.yHotspot-c.y,h,c.h),cur.hCursor,
                MulDiv(size,w,c.w),MulDiv(size,h,c.h),0,NULL,DI_NORMAL);
            DeleteObject(info.hbmMask);
            if(info.hbmColor)DeleteObject(info.hbmColor);
        }
    }
    GdiFlush();
    DWORD bytes=w*h*4;
    IMFMediaBuffer *buf=NULL;
    IMFSample *sample=NULL;
    BYTE *data;
    HRESULT hr;
    TRY(MFCreateMemoryBuffer(bytes,&buf));
    TRY(IMFMediaBuffer_Lock(buf,&data,NULL,NULL));
    memcpy(data,pixels,bytes);
    TRY(IMFMediaBuffer_Unlock(buf));
    TRY(IMFMediaBuffer_SetCurrentLength(buf,bytes));
    TRY(MFCreateSample(&sample));
    TRY(IMFSample_AddBuffer(sample,buf));
    TRY(IMFSample_SetSampleTime(sample,ms*10000));
    TRY(IMFSample_SetSampleDuration(sample,10000000/30));
    TRY(IMFSinkWriter_WriteSample(writer,stream,sample));
done:
    if(sample)IMFSample_Release(sample);
    if(buf)IMFMediaBuffer_Release(buf);
    return hr;
}

static HRESULT begin(void){
    sw=GetSystemMetrics(SM_CXSCREEN);
    sh=GetSystemMetrics(SM_CYSCREEN);
    ox=region.left; oy=region.top;
    if(!IsRectEmpty(&region)){
        sw=region.right-ox; sh=region.bottom-oy;
    }
    if(sw<64||sh<64)return E_FAIL;
    double scale=fmin(1,fmin(1920.0/sw,1080.0/sh));
    w=(int)(sw*scale)&~1;
    h=(int)(sh*scale)&~1;
    screen=GetDC(NULL);
    dc=CreateCompatibleDC(screen);
    BITMAPINFO bi={0};
    bi.bmiHeader=(BITMAPINFOHEADER){sizeof(BITMAPINFOHEADER),w,h,1,32,BI_RGB};
    bitmap=CreateDIBSection(screen,&bi,DIB_RGB_COLORS,&pixels,NULL,0);
    if(!screen||!dc||!bitmap)return E_FAIL;
    original=SelectObject(dc,bitmap);
    if(!original)return E_FAIL;
    SetStretchBltMode(dc,HALFTONE);
    SetBrushOrgEx(dc,0,0,NULL);
    SYSTEMTIME t;
    GetLocalTime(&t);
    if(swprintf(file,MAX_PATH,L"%ls\\DogSC-%04u%02u%02u-%02u%02u%02u-%03u.mp4",folder,
        t.wYear,t.wMonth,t.wDay,t.wHour,t.wMinute,t.wSecond,t.wMilliseconds)<0)return E_FAIL;
    if(GetFileAttributesW(file)!=INVALID_FILE_ATTRIBUTES)return HRESULT_FROM_WIN32(ERROR_FILE_EXISTS);
    HRESULT hr;
    TRY(MFCreateSinkWriterFromURL(file,NULL,NULL,&writer));
    TRY(configure(TRUE));
    BOOL audio=SendMessage(micBox,BM_GETCHECK,0,0)==BST_CHECKED;
    if(audio){
        TRY(openMic());
        TRY(audioType(TRUE));
    }
    TRY(configure(FALSE));
    if(audio)TRY(audioType(FALSE));
    TRY(IMFSinkWriter_BeginWriting(writer));
    active=TRUE;
    autoZoom=SendMessage(zoom,BM_GETCHECK,0,0)==BST_CHECKED;
    pressed=TRUE;
    lastClick=-3000;
    ShowWindow(mainWin,SW_MINIMIZE);
    started=GetTickCount64();
    if(mic && waveInStart(mic))return E_FAIL;
    TRY(frame(0));
    if(!SetTimer(mainWin,1,33,NULL))hr=E_FAIL;
done:
    return hr;
}

static HWND pauseBtn,area,overlay;
static BOOL paused;
static ULONGLONG pauseAt;
static void finish(HRESULT hr){
    KillTimer(mainWin,1);
    HRESULT sound=closeMic();
    if(SUCCEEDED(hr))hr=sound;
    if(active){
        active=FALSE;
        HRESULT result=IMFSinkWriter_Finalize(writer);
        if(SUCCEEDED(hr))hr=result;
    }
    if(writer)IMFSinkWriter_Release(writer);
    writer=NULL;
    if(original)SelectObject(dc,original);
    if(bitmap)DeleteObject(bitmap);
    if(dc)DeleteDC(dc);
    if(screen)ReleaseDC(NULL,screen);
    original=NULL;bitmap=NULL;dc=screen=NULL;
    paused=FALSE;
    SetWindowText(pauseBtn,L"暂停");
    EnableWindow(pauseBtn,FALSE);
    EnableWindow(micBox,TRUE);
    EnableWindow(zoom,TRUE);
    EnableWindow(area,TRUE);
    SetWindowText(record,L"开始录制");
    SetWindowText(mainWin,L"DogSC  /  Windows Preview");
    ShowWindow(mainWin,SW_RESTORE);
    if(FAILED(hr)){
        WCHAR msg[200];
        swprintf(msg,200,L"录制未完成 (0x%08lX)。请检查视频目录、磁盘空间、媒体功能和麦克风权限。可取消勾选麦克风重试。",hr);
        SetWindowText(status,L"未完成");
        MessageBox(mainWin,msg,L"DogSC",MB_ICONERROR);
    }else{
        SetWindowText(status,L"已保存到视频文件夹");
        ShellExecute(mainWin,L"open",folder,NULL,NULL,SW_NORMAL);
    }
}

static void toggle(void){
    if(active){finish(S_OK);return;}
    EnableWindow(micBox,FALSE);
    EnableWindow(zoom,FALSE);
    EnableWindow(area,FALSE);
    SetWindowText(record,L"停止并保存");
    EnableWindow(pauseBtn,TRUE);
    SetWindowText(status,L"正在录制");
    HRESULT hr=begin();
    if(FAILED(hr))finish(hr);
}

static LRESULT CALLBACK selectProc(HWND win,UINT msg,WPARAM wp,LPARAM lp){
    static POINT start;
    static RECT box;
    POINT p;
    switch(msg){
    case WM_KEYDOWN:
        if(wp==VK_ESCAPE)DestroyWindow(win);
        return 0;
    case WM_LBUTTONDOWN:
        SetCapture(win);GetCursorPos(&start);return 0;
    case WM_MOUSEMOVE:
    case WM_LBUTTONUP:
        if(GetCapture()!=win)return 0;
        GetCursorPos(&p);
        box=(RECT){max(0,min(start.x,p.x)),max(0,min(start.y,p.y)),
            min(GetSystemMetrics(SM_CXSCREEN),max(start.x,p.x)),
            min(GetSystemMetrics(SM_CYSCREEN),max(start.y,p.y))};
        InvalidateRect(win,NULL,TRUE);
        if(msg==WM_LBUTTONUP){
            ReleaseCapture();
            if(box.right-box.left>=64 && box.bottom-box.top>=64){
                region=box;
                SetWindowText(area,L"恢复全屏");
            }
            DestroyWindow(win);
        }
        return 0;
    case WM_PAINT:{
        PAINTSTRUCT ps;
        HDC d=BeginPaint(win,&ps);
        FillRect(d,&box,GetStockObject(WHITE_BRUSH));
        EndPaint(win,&ps);return 0;
    }
    case WM_DESTROY:
        overlay=NULL;SetRectEmpty(&box);ShowWindow(mainWin,SW_RESTORE);return 0;
    }
    return DefWindowProc(win,msg,wp,lp);
}

static LRESULT CALLBACK proc(HWND win,UINT msg,WPARAM wp,LPARAM lp){
    switch(msg){
    case WM_HOTKEY:
        if(!overlay)toggle();
        return 0;
    case WM_COMMAND:
        switch(LOWORD(wp)){
        case 1:toggle();break;
        case 2:ShellExecute(win,L"open",folder,NULL,NULL,SW_NORMAL);break;
        case 3:
            if(!active)break;
            paused=!paused;
            if(mic && (paused?waveInStop(mic):waveInStart(mic))){finish(E_FAIL);break;}
            if(paused)pauseAt=GetTickCount64();
            else started+=GetTickCount64()-pauseAt;
            SetWindowText(pauseBtn,paused?L"继续":L"暂停");
            SetWindowText(status,paused?L"已暂停":L"正在录制");
            SetWindowText(win,paused?L"DogSC  /  已暂停":L"DogSC  /  录制中");
            if(!paused)ShowWindow(win,SW_MINIMIZE);
            break;
        case 4:
            if(!IsRectEmpty(&region)){
                SetRectEmpty(&region);SetWindowText(area,L"框选区域");break;
            }
            ShowWindow(win,SW_HIDE);
            overlay=CreateWindowEx(WS_EX_LAYERED|WS_EX_TOPMOST,L"DogSelection",L"",WS_POPUP,
                0,0,GetSystemMetrics(SM_CXSCREEN),GetSystemMetrics(SM_CYSCREEN),NULL,NULL,GetModuleHandle(NULL),NULL);
            if(!overlay){ShowWindow(win,SW_RESTORE);break;}
            SetLayeredWindowAttributes(overlay,RGB(255,255,255),110,LWA_ALPHA|LWA_COLORKEY);
            ShowWindow(overlay,SW_SHOW);
            break;
        }
        return 0;
    case WM_TIMER:
        if(active&&!paused){
            LONGLONG ms=GetTickCount64()-started;
            WCHAR title[80];
            swprintf(title,80,L"DogSC  /  正在录制  %02lld:%02lld",ms/60000,ms/1000%60);
            SetWindowText(win,title);
            HRESULT hr=drainMic(FALSE);
            if(SUCCEEDED(hr))hr=frame(ms);
            if(FAILED(hr))finish(hr);
        }
        return 0;
    case WM_DISPLAYCHANGE:
        if(active)finish(S_OK);
        SetRectEmpty(&region);SetWindowText(area,L"框选区域");return 0;
    case WM_CLOSE:
        if(active)finish(S_OK);
        DestroyWindow(win);return 0;
    case WM_DESTROY:
        UnregisterHotKey(win,1);
        PostQuitMessage(0);return 0;
    }
    return DefWindowProc(win,msg,wp,lp);
}

static HFONT font;
static HWND control(int id,LPCWSTR label,int x,int y,int width,DWORD style){
    HWND child=CreateWindow(id?L"BUTTON":L"STATIC",label,WS_CHILD|WS_VISIBLE|style,
        x,y,width,34,mainWin,(HMENU)(INT_PTR)id,GetModuleHandle(NULL),NULL);
    SendMessage(child,WM_SETFONT,(WPARAM)font,TRUE);
    return child;
}
int WINAPI WinMain(HINSTANCE app,HINSTANCE prev,LPSTR args,int show){
    SetProcessDPIAware();
    if(FAILED(CoInitializeEx(NULL,COINIT_APARTMENTTHREADED)))return 1;
    if(FAILED(MFStartup(MF_VERSION,MFSTARTUP_FULL))||
       FAILED(SHGetFolderPath(NULL,CSIDL_MYVIDEO|CSIDL_FLAG_CREATE,NULL,0,folder))){
        MessageBox(NULL,L"请检查 Windows 媒体功能和视频文件夹。",L"DogSC",MB_ICONERROR);return 1;
    }
    WNDCLASS wc={.lpfnWndProc=selectProc,.hInstance=app,.hCursor=LoadCursor(NULL,IDC_CROSS),
        .hbrBackground=GetStockObject(BLACK_BRUSH),.lpszClassName=L"DogSelection"};
    RegisterClass(&wc);
    wc.lpfnWndProc=proc;
    wc.hCursor=LoadCursor(NULL,IDC_ARROW);
    wc.hIcon=LoadIcon(app,MAKEINTRESOURCE(101));
    wc.hbrBackground=(HBRUSH)(COLOR_BTNFACE+1);
    wc.lpszClassName=L"DogSCWindow";
    RegisterClass(&wc);
    mainWin=CreateWindow(wc.lpszClassName,L"DogSC  /  Windows Preview",
        WS_OVERLAPPED|WS_CAPTION|WS_SYSMENU|WS_MINIMIZEBOX,CW_USEDEFAULT,CW_USEDEFAULT,474,285,
        NULL,NULL,app,NULL);
    if(!mainWin)return 1;
    SetWindowDisplayAffinity(mainWin,0x11);
    font=CreateFont(-16,0,0,0,400,0,0,0,DEFAULT_CHARSET,0,0,CLEARTYPE_QUALITY,0,L"Microsoft YaHei UI");
    hotkey=RegisterHotKey(mainWin,1,MOD_CONTROL|MOD_ALT|MOD_NOREPEAT,'R');
    status=control(0,L"准备就绪",20,20,205,0);
    control(0,L"MP4   /   H.264   /   30 fps",248,20,190,0);
    area=control(4,L"框选区域",20,56,130,0);
    zoom=control(5,L"点击自动放大",170,56,160,BS_AUTOCHECKBOX);
    SendMessage(zoom,BM_SETCHECK,BST_CHECKED,0);
    micBox=control(6,L"麦克风",340,56,100,BS_AUTOCHECKBOX);
    record=control(1,L"开始录制",20,110,180,BS_DEFPUSHBUTTON);
    pauseBtn=control(3,L"暂停",210,110,90,0);
    EnableWindow(pauseBtn,FALSE);
    control(2,L"打开视频目录",310,110,126,0);
    control(0,hotkey?L"Ctrl + Alt + R   开始或停止录制":L"快捷键被占用，请从任务栏恢复窗口停止录制",20,168,420,0);
    control(0,L"默认录制主屏幕，框选时按 Esc 取消。",20,198,420,0);
    ShowWindow(mainWin,SW_SHOW);
    MSG msg;
    while(GetMessage(&msg,NULL,0,0)>0){
        TranslateMessage(&msg);
        DispatchMessage(&msg);
    }
    DeleteObject(font);
    MFShutdown();
    CoUninitialize();
    return 0;
}
