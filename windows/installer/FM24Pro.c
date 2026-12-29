/* One portable installer for Epic x64. No runtime dependency on Python,
 * PowerShell or a pre-existing test directory. All writes are create-new. */
#define WIN32_LEAN_AND_MEAN

#define _UNICODE
#include <windows.h>
#include <shellapi.h>
#include <tlhelp32.h>
#include <commdlg.h>
#include <shlobj.h>
#include <bcrypt.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <wchar.h>
#include "zstd.h"

#define COUNT(a) (sizeof(a)/sizeof((a)[0]))
typedef struct {
    const wchar_t *leaf;
    const char *sha;
    unsigned archive,offset,bytes,raw,size;
    const unsigned char *patch;
    size_t patchsize;
} Panel;
#include "manifest.h"
_Static_assert(COUNT(panels)==48+79+52,"Unexpected skin size");
#define EXE_HASH "33e8a2e48c4986f2a15e11c4c93aca1199029d66b19bd765403eb22dea265378"
#define TITLE L"FM24Pro 0.1.2  ·  Epic Windows x64"
#define MARK L".fm24pro-012"
typedef struct {wchar_t v[1024];} Path;
static Path game,home,kit,skin,skins,proxy,core,stage,receipt;
static wchar_t token[2304],message[3100];
static unsigned char *archive[3];
static DWORD archive_size[3];
static int quiet;
static int report(int result,const wchar_t *s){
    if(!quiet)MessageBoxW(NULL,s,TITLE,MB_OK|(result?MB_ICONWARNING:MB_ICONINFORMATION));
    return result;
}
static bool folder(const wchar_t *s){
    DWORD a=GetFileAttributesW(s);
    return a!=INVALID_FILE_ATTRIBUTES && (a&FILE_ATTRIBUTE_DIRECTORY) && !(a&FILE_ATTRIBUTE_REPARSE_POINT);
}
static bool missing(const wchar_t *s){
    DWORD a=GetFileAttributesW(s),e=GetLastError();
    return a==INVALID_FILE_ATTRIBUTES && (e==ERROR_FILE_NOT_FOUND || e==ERROR_PATH_NOT_FOUND);
}
static bool mkdir1(const wchar_t *s){return folder(s) || (missing(s) && CreateDirectoryW(s,NULL));}
static Path child(Path a,const wchar_t *leaf){
    if(wcslen(a.v)+wcslen(leaf)+2>COUNT(a.v))ExitProcess(90);
    wcscat(a.v,L"\\");wcscat(a.v,leaf);return a;
}
static void parent(Path *p){
    wchar_t *end=wcsrchr(p->v,L'\\');
    if(end)*end=0;
}
static bool parents(Path root,Path file,bool create){
    if(!folder(root.v))return false;
    for(wchar_t *it=file.v+wcslen(root.v)+1;*it;it++)if(*it==L'\\'){
        *it=0;
        if(create?!mkdir1(file.v):!folder(file.v))return false;
        *it=L'\\';
    }
    return true;
}
static bool running(void){
    HANDLE snap=CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS,0);
    if(snap==INVALID_HANDLE_VALUE)return true;
    PROCESSENTRY32W e={0};e.dwSize=sizeof e;
    bool busy=true;
    if(Process32FirstW(snap,&e)){
        busy=false;
        do{if(!_wcsicmp(e.szExeFile,L"fm.exe")){busy=true;break;}}while(Process32NextW(snap,&e));
    }
    CloseHandle(snap);return busy;
}
static bool sha(const void *data,DWORD len,const char *expected){
    BCRYPT_ALG_HANDLE alg=NULL;
    unsigned char hash[32]; char hex[65];
    if(BCryptOpenAlgorithmProvider(&alg,BCRYPT_SHA256_ALGORITHM,NULL,0)!=0)return false;
    NTSTATUS rc=BCryptHash(alg,NULL,0,(PUCHAR)data,len,hash,sizeof hash);
    BCryptCloseAlgorithmProvider(alg,0);
    if(rc)return false;
    for(int i=0;i<32;i++)sprintf(hex+2*i,"%02x",hash[i]);
    return !strcmp(hex,expected);
}
static unsigned char *read_file(Path p,const char *digest,DWORD *length){
    HANDLE h=CreateFileW(p.v,GENERIC_READ,FILE_SHARE_READ,NULL,OPEN_EXISTING,FILE_FLAG_OPEN_REPARSE_POINT,NULL);
    if(h==INVALID_HANDLE_VALUE)return NULL;
    BY_HANDLE_FILE_INFORMATION info;
    LARGE_INTEGER size;
    unsigned char *buf=NULL; DWORD got=0;
    if(GetFileInformationByHandle(h,&info) && !(info.dwFileAttributes&(FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT)) &&
        GetFileSizeEx(h,&size) && size.QuadPart>0 && size.QuadPart<=600*1024*1024 &&
        (digest || size.QuadPart<=sizeof token)){
        DWORD n=size.LowPart;
        buf=malloc(n);
        if(!buf || !ReadFile(h,buf,n,&got,NULL) || got!=n || (digest && !sha(buf,n,digest))){
            free(buf);buf=NULL;
        }else if(length)*length=n;
    }
    CloseHandle(h);return buf;
}
static bool matches(Path p,const char *digest){
    unsigned char *buf=read_file(p,digest,NULL);
    if(!buf)return false;
    free(buf);return true;
}
static bool create(Path p,const void *data,DWORD len){
    HANDLE h=CreateFileW(p.v,GENERIC_WRITE,0,NULL,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,NULL);
    if(h==INVALID_HANDLE_VALUE)return false;
    DWORD wrote=0;
    bool ok=WriteFile(h,data,len,&wrote,NULL) && wrote==len && FlushFileBuffers(h);
    if(!CloseHandle(h))ok=false;
    if(!ok)DeleteFileW(p.v);
    return ok;
}
static bool copy_checked(Path p,const wchar_t *name,const char *sum){
    DWORD n;unsigned char *buf=read_file(child(kit,name),sum,&n);
    if(!buf)return false;
    bool ok=create(p,buf,n);
    free(buf);return ok;
}
/* Decode XML differences with the stock member as dictionary. Standalone
 * artwork uses no dictionary. Both share the same hash and ownership checks. */
static bool panel_file(const Panel *r){
    Path dst=child(stage,r->leaf);
    if(!parents(stage,dst,true))return false;
    unsigned char *dict=NULL,*out=NULL;
    bool ok=false;
    ZSTD_DCtx *ctx=ZSTD_createDCtx();
    if(!ctx)return false;
    if(r->archive){
        unsigned a=r->archive;
        if(a>2 || r->offset>archive_size[a] || r->bytes>archive_size[a]-r->offset)goto done;
        unsigned pos=r->offset,end=pos+r->bytes,used=0;
        dict=malloc(r->raw);
        if(!dict)goto done;
        while(pos<end){
            uint32_t len;
            if(end-pos<4)goto done;
            memcpy(&len,archive[a]+pos,4);pos+=4;
            if(!len || len>end-pos)goto done;
            size_t n=ZSTD_decompress(dict+used,r->raw-used,archive[a]+pos,len);
            if(ZSTD_isError(n)||n>r->raw-used)goto done;
            pos+=len;used+=(unsigned)n;
        }
        if(used!=r->raw)goto done;
    }
    out=malloc(r->size);
    if(!out)goto done;
    size_t n=ZSTD_decompress_usingDict(ctx,out,r->size,r->patch,r->patchsize,dict,r->raw);
    ok=n==r->size && sha(out,r->size,r->sha) && create(dst,out,r->size);
done:
    ZSTD_freeDCtx(ctx);free(dict);free(out);return ok;
}
static DWORD token_size(void){return (DWORD)(sizeof(wchar_t)*wcslen(token));}
static bool ours(Path root){
    if(!folder(root.v))return false;
    DWORD n;unsigned char *buf=read_file(child(root,MARK),NULL,&n);
    bool ok=buf && n==token_size() && !memcmp(buf,token,n);
    free(buf);return ok;
}
static bool valid_skin(Path root){
    if(!ours(root))return false;
    for(unsigned j=0;j<COUNT(panels);j++){
        Path file=child(root,panels[j].leaf);
        if(!parents(root,file,false)||!matches(file,panels[j].sha))return false;
    }
    return true;
}
/* Remove only owned, unchanged files. Never recursively remove an unknown tree. */
static bool clean_skin(Path root){
    bool ok=true;
    if(!folder(root.v))return false;
    for(unsigned j=0;j<COUNT(panels);++j){
        Path p=child(root,panels[j].leaf);
        if(missing(p.v))continue;
        if(!parents(root,p,false) || !matches(p,panels[j].sha) || !DeleteFileW(p.v)){ok=false;continue;}
        parent(&p);
        while(wcslen(p.v)>wcslen(root.v)){
            if(!RemoveDirectoryW(p.v))break;
            parent(&p);
        }
    }
    Path marker=child(root,MARK);
    if(ok && !missing(marker.v))ok=ours(root)&&DeleteFileW(marker.v);
    if(ok)RemoveDirectoryW(root.v);
    return ok;
}
static int change(bool remove_mode){
    if(running())return report(2,L"请先保存并完全退出 FM24，再重试。");
    if(!folder(game.v)||!folder(home.v)||!folder(kit.v))
        return report(3,L"请先运行一次原版，再选择正确的游戏和用户数据文件夹。请选择实际文件夹，不能选符号链接。");
    wchar_t sys[MAX_PATH];DWORD sn=GetSystemDirectoryW(sys,MAX_PATH);
    if(!remove_mode && (!sn || sn>=MAX_PATH || _wcsicmp(sys,L"C:\\Windows\\System32")))
        return report(4,L"此测试版只适用于系统目录为 C:\\Windows 的 Windows x64。");
    if(wcslen(game.v)>210 || wcslen(home.v)>136 || wcslen(kit.v)>216 ||
        WideCharToMultiByte(CP_UTF8,0,game.v,-1,NULL,0,NULL,NULL)>220)
        return report(5,L"路径太长。请把游戏、用户数据或解压包放在较短路径，再试一次。");
    skins=child(home,L"skins");
    skin=child(skins,L"fm24pro_012");
    core=child(game,L"FMProCore.dll");proxy=child(game,L"winmm.dll");
    swprintf(token,COUNT(token),L"FM24Pro 0.1.2\n%hs\n%hs\n%ls\n%ls\n",CORE_HASH,PROXY_HASH,game.v,skin.v);
    if(!missing(skins.v)&&!folder(skins.v))return report(6,L"skins 不是普通目录，未改动。");
    Path prior_skin=child(skins,L"fm24pro_011");
    if(missing(skin.v) && folder(prior_skin.v) && !missing(child(prior_skin,L".fm24pro-011").v))
        return report(7,L"检测到 0.1.1 皮肤凭证，未改动。请先用 0.1.1 包中的 FM24Pro.exe 选择「否」卸载旧版，再安装 0.1.2。");
    Path old_skin=child(skins,L"fm24pro_010");
    if(missing(skin.v) && folder(old_skin.v) && !missing(child(old_skin,L".fm24pro-010").v))
        return report(7,L"检测到 0.1.0 皮肤凭证，未改动。请先用 0.1.0 包中的 FM24Pro.exe 选择「否」卸载旧版，再安装 0.1.2。");
    bool absent=missing(skin.v)&&missing(core.v)&&missing(proxy.v);
    if(!absent){
        if(!ours(skin) || (!missing(proxy.v)&&!matches(proxy,PROXY_HASH)) ||
            (!missing(core.v)&&!matches(core,CORE_HASH)))
            return report(10,L"发现同名皮肤或 DLL，归属或校验不符。已停止，未覆盖。请用对应版本卸载，或检查所选用户目录。");
    }
    if(remove_mode){
        if(absent)return report(0,L"所选位置没有本版补丁。");
        for(unsigned i=0;i<COUNT(panels);i++){
            Path p=child(skin,panels[i].leaf);
            if(!missing(p.v) && (!parents(skin,p,false)||!matches(p,panels[i].sha)))
                return report(11,L"检测到改过的界面、动图或图标文件。先备份改动并恢复原文件，再用本包卸载。");
        }
        if((!missing(proxy.v)&&!DeleteFileW(proxy.v)) || (!missing(core.v)&&!DeleteFileW(core.v)) || !clean_skin(skin))
            return report(12,L"部分文件被占用或不可写。关闭游戏和其他程序后再次选择卸载。");
        return report(0,L"已卸载本包文件。存档、配套数据和额外添加的文件均保留。下次从 Epic 正常启动。");
    }
    if(!matches(child(game,L"fm.exe"),EXE_HASH))
        return report(20,L"只支持 Epic 版 FM24 24.4.2（2081827）x64 指定构建。此程序不匹配，未安装。");
    archive[1]=read_file(child(game,L"data\\game\\panels.fmf"),PANELS_HASH,&archive_size[1]);
    archive[2]=read_file(child(game,L"data\\game\\skins.fmf"),SKINS_HASH,&archive_size[2]);
    if(!archive[1]||!archive[2])return report(21,L"找不到匹配的原版界面资源。请检查安装目录并在 Epic 验证文件。");
    if(!matches(child(kit,L"FMProCore.dll"),CORE_HASH)||!matches(child(kit,L"winmm.dll"),PROXY_HASH))
        return report(22,L"下载包中的文件不完整或版本不符。请重新完整解压。");
    if(!absent) {
        if(valid_skin(skin)&&matches(core,CORE_HASH)&&matches(proxy,PROXY_HASH))
            return report(0,L"本版已安装，文件校验通过。请用 Epic 启动游戏并选择 FM24Pro 0.1.2 皮肤。");
        return report(23,L"旧安装有文件缺失或内容变化。请先卸载本版，再安装。");
    }
    bool created=missing(skins.v);
    if(!mkdir1(skins.v))return report(24,L"无法写入 skins。请检查文档目录和写入权限。");
    wchar_t tmp[72];
    swprintf(tmp,COUNT(tmp),L".fm24pro-stage-%lu-%llu",GetCurrentProcessId(),(unsigned long long)GetTickCount64());
    stage=child(skins,tmp);
    if(!CreateDirectoryW(stage.v,NULL))return report(25,L"无法建立临时皮肤目录。请检查可用空间和权限。");
    bool core_ok=false,skin_ok=false,proxy_ok=false;
    for(unsigned i=0;i<COUNT(panels);i++)if(!panel_file(&panels[i]))goto fail;
    if(!create(child(stage,MARK),token,token_size()) || !valid_skin(stage)||running())goto fail;
    core_ok=copy_checked(core,L"FMProCore.dll",CORE_HASH);
    if(!core_ok || !matches(core,CORE_HASH))goto fail;
    skin_ok=MoveFileExW(stage.v,skin.v,MOVEFILE_WRITE_THROUGH);
    if(!skin_ok || running())goto fail;
    /* Publish the loader last. No overwrite or replacement of existing DLLs. */
    proxy_ok=copy_checked(proxy,L"winmm.dll",PROXY_HASH);
    if(!proxy_ok || !matches(proxy,PROXY_HASH))goto fail;
    return report(0,L"安装成功！\n\n1. 从 Epic 正常启动 FM24。\n2. 偏好设置 → 界面 → 皮肤，选择 FM24Pro 0.1.2，重新加载。\n3. 用测试档进入战术页，检查两块球场和职责弹窗里的图标与动图。\n\n请保留解压包，以后用同一程序卸载。");
fail:
    if(proxy_ok && matches(proxy,PROXY_HASH))DeleteFileW(proxy.v);
    if(core_ok && matches(core,CORE_HASH))DeleteFileW(core.v);
    clean_skin(skin_ok?skin:stage);
    if(created)RemoveDirectoryW(skins.v);
    return report(26,L"安装未完成，已尝试撤销本次写入。请检查游戏是否已退出、路径及文件夹写入权限。");
}
static bool pick_game(void){
    OPENFILENAMEW box={0};box.lStructSize=sizeof box;
    box.lpstrFilter=L"Football Manager 2024 (fm.exe)\0fm.exe\0\0";
    box.lpstrFile=game.v;box.nMaxFile=COUNT(game.v);
    box.lpstrTitle=L"选择 Epic 原版游戏文件夹里的 fm.exe";
    box.Flags=OFN_FILEMUSTEXIST|OFN_PATHMUSTEXIST|OFN_NOCHANGEDIR|OFN_DONTADDTORECENT;
    if(!GetOpenFileNameW(&box))return false;
    const wchar_t *s=wcsrchr(game.v,L'\\');
    if(!s || _wcsicmp(s+1,L"fm.exe"))return false;
    parent(&game);return true;
}
static bool pick_data(void){
    if(SUCCEEDED(SHGetFolderPathW(NULL,CSIDL_PERSONAL,NULL,SHGFP_TYPE_CURRENT,home.v))){
        home=child(home,L"Sports Interactive\\Football Manager 2024");
        if(folder(home.v)){
            swprintf(message,COUNT(message),L"使用这个 FM24 用户数据文件夹？\n\n%ls\n\n默认设置选「是」。改过用户数据位置选「否」，再选包含 games 的文件夹。",home.v);
            int b=MessageBoxW(NULL,message,TITLE,MB_YESNOCANCEL|MB_ICONQUESTION);
            if(b==IDYES)return true;
            if(b!=IDNO)return false;
        }
    }
    BROWSEINFOW box={0};
    box.lpszTitle=L"选择含 games 的 Football Manager 2024 用户数据目录，不要选择 games 或 skins 本身";
    box.ulFlags=BIF_RETURNONLYFSDIRS|BIF_NEWDIALOGSTYLE|BIF_NONEWFOLDERBUTTON;
    PIDLIST_ABSOLUTE item=SHBrowseForFolderW(&box);
    if(!item)return false;
    bool ok=SHGetPathFromIDListW(item,home.v);
    CoTaskMemFree(item);
    if(ok && !folder(child(home,L"games").v) && !folder(child(home,L"skins").v)){
        report(3,L"所选目录里没有 games 或 skins。请先运行原版再选择用户数据目录。");return false;
    }
    return ok;
}
int WINAPI wWinMain(HINSTANCE h,HINSTANCE old,PWSTR cmd,int show){
    (void)h;(void)old;(void)cmd;(void)show;
    SetDefaultDllDirectories(LOAD_LIBRARY_SEARCH_SYSTEM32);
    DWORD n=GetModuleFileNameW(NULL,kit.v,COUNT(kit.v));
    if(!n || n>=COUNT(kit.v))return 3;
    parent(&kit);kit=child(kit,L"Files");
    int argc;wchar_t **argv=CommandLineToArgvW(GetCommandLineW(),&argc);
    if(!argv)return 3;
    if(argc>1){
        quiet=1;
        if(argc!=4 || (wcscmp(argv[1],L"--install") && wcscmp(argv[1],L"--uninstall")))return 1;
        DWORD g=GetFullPathNameW(argv[2],COUNT(game.v),game.v,NULL),u=GetFullPathNameW(argv[3],COUNT(home.v),home.v,NULL);
        if(!g||!u||g>=COUNT(game.v)||u>=COUNT(home.v))return 3;
        return change(!wcscmp(argv[1],L"--uninstall"));
    }
    OleInitialize(NULL);
    int b=MessageBoxW(NULL,L"双阶段战术补丁  |  Epic 24.4.2（2081827）\n\n「是」安装或检查本版\n「否」卸载本版\n「取消」退出\n\n请先退出 FM24，保留存档备份。下一步选游戏里的 fm.exe。",TITLE,MB_YESNOCANCEL|MB_ICONINFORMATION);
    if((b!=IDYES && b!=IDNO)||!pick_game()||!pick_data())return 1;
    swprintf(message,COUNT(message),L"确认%ls？\n\n游戏目录\n%ls\n\n用户目录\n%ls\n\n仅处理本补丁的两个 DLL 和 fm24pro_012 皮肤。",b==IDYES?L"安装或检查":L"卸载",game.v,home.v);
    if(MessageBoxW(NULL,message,TITLE,MB_OKCANCEL|MB_ICONQUESTION)!=IDOK)return 1;
    return change(b==IDNO);
}
