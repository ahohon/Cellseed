#ifndef UNICODE
#define UNICODE 1
#endif
#ifndef _UNICODE
#define _UNICODE 1
#endif
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <commdlg.h>
#include "homebrew.hpp"
#include <algorithm>
#include <cmath>
#include <memory>
#include <vector>
#include <map>
#include <utility>
#include "model.hpp"

namespace {
constexpr int W=1080,H=670, Run=105, Pick=110, Mode=111; constexpr UINT_PTR Timer=10;
HWND mainwin{}, buttons[6]{}, output{}; HBRUSH logbrush{}; int selected=0;
double scale=1; int ox=0,oy=0; std::wstring base;
HWND pick{}, modes{}; HANDLE heldElf{}; bool homeShown=false;
const homebrew::Route* homeRoute=&homebrew::routes[homebrew::default_route_index];std::wstring lastInput;
HANDLE child{}, reader{}; ULONGLONG started{},activeTimeout=homebrew::normal_timeout_ms; std::string capture; bool clipped=false,timed=false;
std::map<std::tuple<int,int,char>,HFONT> fonts;
COLORREF color(const wchar_t* c){wchar_t* end{};auto v=wcstoul(c+1,&end,16);return RGB(v>>16,(v>>8)&255,v&255);}
HFONT font(int size,char kind,int scaling=1000){
 auto key=std::make_tuple(size,scaling,kind);auto it=fonts.find(key);
 if(it!=fonts.end())return it->second;
 auto f=CreateFontW(-std::max(1,size*scaling/1000),0,0,0,kind=='b'?FW_BOLD:FW_NORMAL,FALSE,FALSE,FALSE,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,kind=='m'?L"Consolas":L"Segoe UI");
 fonts.emplace(key,f);return f;
}
struct Canvas{
 HDC dc;
 void box(int x,int y,int w,int h,const wchar_t*c,int r){auto b=CreateSolidBrush(color(c));auto bo=SelectObject(dc,b);auto p=SelectObject(dc,GetStockObject(NULL_PEN));RoundRect(dc,x,y,x+w+1,y+h+1,r*2,r*2);SelectObject(dc,p);SelectObject(dc,bo);DeleteObject(b);}
 void rect(int x,int y,int w,int h,const wchar_t*c){RECT r{x,y,x+w,y+h};auto b=CreateSolidBrush(color(c));FillRect(dc,&r,b);DeleteObject(b);}
 void txt(int x,int y,const wchar_t*t,int s,const wchar_t*c,const wchar_t*k){
  std::wstring v=t;
  if(v==L"@OUTPUT")return;
  if(v==L"@TITLE")v=homeShown?L"Homebrew ELF":demos[selected].title;
  if(v==L"@DESC1")v=homeShown?(homebrew::is_spu(homeRoute->profile)?L"Открытый ELF32 · big-endian · SPU ET_EXEC":L"Открытый ELF64 · big-endian · PPC64 ET_EXEC"):demos[selected].desc1;
  if(v==L"@DESC2"){
   if(!homeShown)v=demos[selected].desc2;
   else v=std::wstring(homeRoute->label)+L" · "+homebrew::route_scope(*homeRoute);
  }
  if(v.find(L"@TAG")!=v.npos)v.replace(v.find(L"@TAG"),4,homeShown?L"ELF":demos[selected].tag);
  auto old=SelectObject(dc,font(s,char(*k)));SetBkMode(dc,TRANSPARENT);SetTextColor(dc,color(c));TextOutW(dc,x,y-2,v.c_str(),int(v.size()));SelectObject(dc,old);
 }
 void line(int x,int y,int X,int Y,const wchar_t*c,int n){auto p=CreatePen(PS_SOLID,n,color(c));auto old=SelectObject(dc,p);MoveToEx(dc,x,y,nullptr);LineTo(dc,X,Y);SelectObject(dc,old);DeleteObject(p);}
 void nav(int x,int y,int w,int h,int i){const bool sel=(!homeShown&&i==selected);rect(x,y,w,h,L"#171d2a");if(sel){box(x,y,w,h,L"#253e42",8);box(x,y+12,3,21,L"#73efd2",1);}txt(x+12,y+15,demos[i].tag,11,sel?L"#73efd2":L"#8c9bb3",L"m");txt(x+53,y+14,demos[i].nav,13,sel?L"#eef2ff":L"#aebad0",sel?L"b":L"r");}
 void run(int x,int y,int w,int h){box(x,y,w,h,child?L"#627b82":L"#73efd2",7);POINT v[]={{x+18,y+13},{x+18,y+26},{x+29,y+19}};auto b=CreateSolidBrush(color(L"#101522"));auto ob=SelectObject(dc,b),op=SelectObject(dc,GetStockObject(NULL_PEN));Polygon(dc,v,3);SelectObject(dc,op);SelectObject(dc,ob);DeleteObject(b);txt(x+42,y+10,child?L"Выполняется…":(homeShown?L"Выбрать другой файл":L"Запустить демо"),15,L"#101522",L"b");}
 void scene(){
#include "scene.inc"
 }
};
void paint(HDC target,int id=-1,bool focus=false){
 auto dc=CreateCompatibleDC(target);auto bmp=CreateCompatibleBitmap(target,W,H);auto old=SelectObject(dc,bmp);
 Canvas{dc}.scene();SetStretchBltMode(target,COLORONCOLOR);
 if(id<0){RECT r;GetClientRect(mainwin,&r);Canvas{target}.rect(0,0,r.right,r.bottom,L"#111621");StretchBlt(target,ox,oy,int(W*scale),int(H*scale),dc,0,0,W,H,SRCCOPY);}
 else{int i=id-100;int x=i<5?17:290,y=i<5?154+i*56:286,w=i<5?200:200,h=i<5?45:39;RECT rr;GetClientRect(buttons[i],&rr);StretchBlt(target,0,0,rr.right,rr.bottom,dc,x,y,w,h,SRCCOPY);if(focus){InflateRect(&rr,-3,-3);DrawFocusRect(target,&rr);}}
 SelectObject(dc,old);DeleteObject(bmp);DeleteDC(dc);
}
void layout(){RECT r;GetClientRect(mainwin,&r);scale=std::max(0.1,std::min(double(r.right)/W,double(r.bottom)/H));ox=(r.right-int(scale*W))/2;oy=(r.bottom-int(scale*H))/2;
 auto pos=[](HWND ctrl,int x,int y,int w,int h){MoveWindow(ctrl,ox+int(x*scale),oy+int(y*scale),int(w*scale),int(h*scale),TRUE);};
 for(int i=0;i<5;i++)pos(buttons[i],17,154+56*i,200,45);
 pos(buttons[5],290,286,200,39);pos(output,287,516,738,78);
 pos(modes,17,466,200,280);pos(pick,17,503,200,37);
 for(auto c:{modes,pick})SendMessageW(c,WM_SETFONT,(WPARAM)font(std::max(1,int(14*scale)),'r'),TRUE);
 SendMessageW(output,WM_SETFONT,(WPARAM)font(std::max(1,int(14*scale)),'m'),TRUE);
}
void msg(std::wstring text){SetWindowTextW(output,text.c_str());}
void closeH(HANDLE& h){if(h&&h!=INVALID_HANDLE_VALUE)CloseHandle(h);h=nullptr;}
bool regular(std::wstring p){auto a=GetFileAttributesW(p.c_str());return a!=INVALID_FILE_ATTRIBUTES&&!(a&FILE_ATTRIBUTE_DIRECTORY);}
std::wstring sysError(DWORD e){wchar_t buf[512]{};FormatMessageW(FORMAT_MESSAGE_FROM_SYSTEM|FORMAT_MESSAGE_IGNORE_INSERTS,nullptr,e,0,buf,512,nullptr);return std::to_wstring(e)+L": "+buf;}
void enable(bool b){for(auto h:buttons)EnableWindow(h,b);EnableWindow(modes,b);EnableWindow(pick,b);InvalidateRect(mainwin,nullptr,FALSE);}
void launch(const std::wstring& path,std::wstring cmd,const std::wstring& label,
            std::uint64_t timeout_ms=homebrew::normal_timeout_ms) {
 if(child)return;
 if(cmd.empty()){msg(L"Недопустимый или слишком длинный путь.");return;}
 if(!regular(path)){msg(L"Программа не найдена рядом с меню: "+path);return;}
 SECURITY_ATTRIBUTES sa{sizeof(sa),nullptr,TRUE};HANDLE wr{};if(!CreatePipe(&reader,&wr,&sa,0)){msg(sysError(GetLastError()));return;}
 if(!SetHandleInformation(reader,HANDLE_FLAG_INHERIT,0)){auto e=GetLastError();closeH(wr);closeH(reader);msg(sysError(e));return;}
 HANDLE input=CreateFileW(L"NUL",GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_WRITE,&sa,OPEN_EXISTING,0,nullptr);
 if(input==INVALID_HANDLE_VALUE){auto e=GetLastError();closeH(wr);closeH(reader);msg(sysError(e));return;}
 STARTUPINFOW si{};si.cb=sizeof(si);si.dwFlags=STARTF_USESTDHANDLES;si.hStdOutput=si.hStdError=wr;si.hStdInput=input;
 PROCESS_INFORMATION pi{};
 BOOL ok=CreateProcessW(path.c_str(),cmd.data(),nullptr,nullptr,TRUE,CREATE_NO_WINDOW,nullptr,base.c_str(),&si,&pi);
 auto e=GetLastError();closeH(input);closeH(wr);if(!ok){closeH(reader);msg(L"Не удалось запустить: "+sysError(e));return;}
 CloseHandle(pi.hThread);child=pi.hProcess;started=GetTickCount64();activeTimeout=timeout_ms;capture.clear();clipped=timed=false;msg(L"Запуск: "+label);enable(false);
 if(!SetTimer(mainwin,Timer,30,nullptr)){TerminateProcess(child,1);closeH(child);closeH(reader);enable(true);msg(L"Не удалось запустить таймер слежения за процессом.");}
}
void start(){
 if(child)return;auto& m=demos[selected];const auto path=base+m.exe;
 if(selected==4&&(!regular(base+L"synthetic-fifo.bin")||!regular(base+L"synthetic-positions.bin"))){msg(L"Не найдены тестовые данные RSX. Распакуйте весь архив перед запуском.");return;}
 lastInput.clear();launch(path,fixed_command(path,selected),std::wstring(m.exe)+L" "+m.args);
}
void openHomebrew(){
 if(child)return;std::vector<wchar_t> filename(32768);
 OPENFILENAMEW dialog{};dialog.lStructSize=sizeof(dialog);dialog.hwndOwner=mainwin;
 const auto examples=base+L"examples";dialog.lpstrInitialDir=examples.c_str();
 dialog.lpstrTitle=L"Выберите локальный файл и явно заданный профиль ELF";
 dialog.lpstrFilter=L"Файлы для проверки (*.elf;*.bin;*.self)\0*.elf;*.bin;*.self\0Все файлы (*.*)\0*.*\0\0";dialog.lpstrFile=filename.data();
 dialog.nMaxFile=static_cast<DWORD>(filename.size());dialog.nFilterIndex=1;
 dialog.Flags=OFN_EXPLORER|OFN_FILEMUSTEXIST|OFN_PATHMUSTEXIST|OFN_NOCHANGEDIR|OFN_DONTADDTORECENT|OFN_NODEREFERENCELINKS|OFN_HIDEREADONLY;
 if(!GetOpenFileNameW(&dialog)){const auto e=CommDlgExtendedError();if(e)msg(L"Ошибка выбора файла: "+std::to_wstring(e));return;}
 std::wstring chosen=filename.data();
 if(!homebrew::local_input_path(chosen)){msg(L"Выберите обычный локальный файл (не сеть или специальный путь).");return;}
 auto local=[](const std::wstring& p){auto t=GetDriveTypeW(p.substr(0,3).c_str());return t==DRIVE_FIXED||t==DRIVE_REMOVABLE||t==DRIVE_RAMDISK;};
 if(!local(chosen)){msg(L"Укажите файл на локальном диске.");return;}
 const std::wstring native=L"\\\\?\\"+chosen;
 HANDLE fh=CreateFileW(native.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,
     FILE_ATTRIBUTE_NORMAL|FILE_FLAG_OPEN_REPARSE_POINT,nullptr);
 if(fh==INVALID_HANDLE_VALUE){msg(L"Не удалось открыть выбранный файл: "+sysError(GetLastError()));return;}
 struct guard {HANDLE h;~guard(){if(h)CloseHandle(h);}} hold{fh};
 BY_HANDLE_FILE_INFORMATION fi{};LARGE_INTEGER size{};
 if(GetFileType(fh)!=FILE_TYPE_DISK||!GetFileInformationByHandle(fh,&fi)||(fi.dwFileAttributes&(FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT))||!GetFileSizeEx(fh,&size)){
     msg(L"Нужен обычный локальный файл, а не каталог или ссылка.");return;}
 std::vector<wchar_t> resolved(32768);DWORD sz=GetFinalPathNameByHandleW(fh,resolved.data(),DWORD(resolved.size()),FILE_NAME_NORMALIZED|VOLUME_NAME_DOS);
 if(!sz||sz>=resolved.size()){msg(L"Не удалось проверить локальный путь файла.");return;}
 std::wstring canonical(resolved.data(),sz);if(canonical.compare(0,4,L"\\\\?\\")!=0){msg(L"Не удалось проверить тип пути.");return;}
 chosen=canonical.substr(4);if(!homebrew::local_input_path(chosen)||!local(chosen)){msg(L"Сетевые, специальные и непрямые входные файлы не поддерживаются.");return;}
 const auto sel=SendMessageW(modes,CB_GETCURSEL,0,0);
 const auto* routePtr=homebrew::route_at(sel);
 if(!routePtr){msg(L"Сначала выберите профиль ELF.");return;}
 const auto& route=*routePtr;
 if(size.QuadPart<0){msg(L"Не удалось определить размер выбранного файла. Гость не запущен.");return;}
 const auto bytes=static_cast<std::uint64_t>(size.QuadPart);
 homebrew::Header header{};DWORD got=0;
 const auto prefix=static_cast<DWORD>(homebrew::initial_read_size(bytes));
 if(prefix&&(!ReadFile(fh,header.data(),prefix,&got,nullptr)||got!=prefix)){msg(L"Не удалось прочитать сигнатуру файла. Гость не запущен.");return;}
 const auto remainder=static_cast<DWORD>(homebrew::remaining_elf_header(header,got,bytes,route.profile));
 if(remainder){DWORD rest=0;if(!ReadFile(fh,header.data()+got,remainder,&rest,nullptr)||rest!=remainder){msg(L"Не удалось прочитать заголовок ELF. Гость не запущен.");return;}got+=rest;}
 if(auto why=homebrew::validate(header,got,bytes,route.profile)){msg(why);return;}
 const auto path=base+L"cellseed.exe";auto cmd=homebrew::command(path,route.profile,chosen,header,got,bytes);
 if(cmd.empty()){msg(L"Недопустимый или слишком длинный путь. Гость не запущен.");return;}
 homeRoute=&route;homeShown=true;lastInput=chosen.substr(chosen.find_last_of(L'\\')+1);
 SetWindowTextW(buttons[5],L"Выбрать другой файл");InvalidateRect(mainwin,nullptr,FALSE);for(auto b:buttons)InvalidateRect(b,nullptr,FALSE);
 launch(path,std::move(cmd),
     lastInput+L"  "+route.label+L"  |  "+homebrew::route_scope(route)+
     L"  |  лимит "+std::to_wstring(route.timeout_ms/1000)+L" с",route.timeout_ms);
 if(child){heldElf=fh;hold.h=nullptr;} // read-only handle prevents replacement/write until exit
}
void poll(){
 if(!child)return;char buf[4096];DWORD avail,n;
 for(int loop=0;loop<64&&PeekNamedPipe(reader,nullptr,0,nullptr,&avail,nullptr)&&avail;++loop){
  if(!ReadFile(reader,buf,std::min<DWORD>(sizeof buf,avail),&n,nullptr)||!n)break;
  size_t use=std::min<size_t>(n,32768-capture.size());capture.append(buf,use);clipped|=(use<n);
 }
 if(!timed&&GetTickCount64()-started>=activeTimeout){timed=true;TerminateProcess(child,1);}
 if(WaitForSingleObject(child,0)!=WAIT_OBJECT_0)return;
 if(PeekNamedPipe(reader,nullptr,0,nullptr,&avail,nullptr)&&avail)return; // drain next tick
 DWORD code=0;const BOOL haveCode=GetExitCodeProcess(child,&code);const DWORD exitErr=haveCode?0:GetLastError();KillTimer(mainwin,Timer);closeH(child);closeH(reader);closeH(heldElf);
 std::wstring out=!haveCode?L"Не удалось прочитать код завершения: "+sysError(exitErr):(timed?L"Остановлено: превышен лимит "+std::to_wstring(activeTimeout/1000)+L" секунд.":(homeShown?(homeRoute->image_only?(code==0?L"ELF: образ проверен; гость не запускался.":L"ELF: проверка не прошла; гость не запускался."):(code==0?L"ELF: CLI завершился успешно.":L"ELF: CLI вернул ошибку.")):(code==0?L"Демо завершено.":L"Ошибка демо.")));if(haveCode)out+=L"  Код: "+std::to_wstring(code);out+=L"\r\n";
 if(homeShown)out+=lastInput+L"  "+homeRoute->label+L"\r\n"+homeRoute->flag+L"  |  "+homebrew::route_scope(*homeRoute)+L"  |  лимит "+std::to_wstring(activeTimeout/1000)+L" с\r\n";
 int len=MultiByteToWideChar(CP_UTF8,0,capture.data(),int(capture.size()),nullptr,0);std::wstring data(len,0);if(len)MultiByteToWideChar(CP_UTF8,0,capture.data(),int(capture.size()),data.data(),len);
 for(size_t i=0;i<data.size();i++){if(data[i]==L'\n'&&(i==0||data[i-1]!=L'\r'))out+=L'\r';out+=data[i];}
 if(clipped)out+=L"\r\n[Вывод ограничен: 32 КиБ.]";msg(out);enable(true);SetFocus(buttons[5]);
}
LRESULT CALLBACK Window(HWND hwnd,UINT m,WPARAM wp,LPARAM lp){
 switch(m){
 case WM_CREATE:{mainwin=hwnd;for(int i=0;i<6;i++)buttons[i]=CreateWindowExW(0,L"BUTTON",i<5?demos[i].nav:L"Запустить демо",WS_CHILD|WS_VISIBLE|WS_TABSTOP|BS_OWNERDRAW,0,0,1,1,hwnd,(HMENU)(INT_PTR)(100+i),nullptr,nullptr);
 modes=CreateWindowExW(0,L"COMBOBOX",L"Профиль homebrew",WS_CHILD|WS_VISIBLE|WS_TABSTOP|CBS_DROPDOWNLIST,0,0,1,1,hwnd,(HMENU)(INT_PTR)Mode,nullptr,nullptr);
 for(const auto& route:homebrew::routes)
  if(SendMessageW(modes,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(route.label))<0)return -1;
 SendMessageW(modes,CB_SETCURSEL,homebrew::default_route_index,0);
 pick=CreateWindowExW(0,L"BUTTON",L"Проверить файл…",WS_CHILD|WS_VISIBLE|WS_TABSTOP|BS_PUSHBUTTON,0,0,1,1,hwnd,(HMENU)(INT_PTR)Pick,nullptr,nullptr);
 output=CreateWindowExW(0,L"EDIT",L"Выберите демо и нажмите «Запустить».",WS_CHILD|WS_VISIBLE|WS_TABSTOP|ES_MULTILINE|ES_READONLY|ES_AUTOVSCROLL|WS_VSCROLL,0,0,1,1,hwnd,(HMENU)200,nullptr,nullptr);logbrush=CreateSolidBrush(color(L"#0d121c"));layout();return 0;}
 case WM_ERASEBKGND:return 1;
 case WM_PAINT:{PAINTSTRUCT ps;auto h=BeginPaint(hwnd,&ps);paint(h);EndPaint(hwnd,&ps);return 0;}
 case WM_SIZE:if(output)layout();InvalidateRect(hwnd,nullptr,FALSE);return 0;
 case WM_GETMINMAXINFO:{auto p=(MINMAXINFO*)lp;p->ptMinTrackSize={760,510};return 0;}
 case WM_DRAWITEM:{auto d=(DRAWITEMSTRUCT*)lp;if(d->CtlID>=100&&d->CtlID<=105){paint(d->hDC,d->CtlID,bool(d->itemState&ODS_FOCUS));return TRUE;}break;}
 case WM_CTLCOLORSTATIC:case WM_CTLCOLOREDIT:if((HWND)lp==output){SetBkColor((HDC)wp,color(L"#0d121c"));SetTextColor((HDC)wp,color(L"#d1dded"));return (LRESULT)logbrush;}break;
 case WM_COMMAND:if(HIWORD(wp)==BN_CLICKED&&!child){int id=LOWORD(wp);if(valid_id(id-100)){selected=id-100;homeShown=false;SetWindowTextW(buttons[5],L"Запустить демо");msg(L"Выберите демо и нажмите «Запустить».");InvalidateRect(hwnd,nullptr,FALSE);for(auto b:buttons)InvalidateRect(b,nullptr,FALSE);}else if(id==Pick||(id==Run&&homeShown))openHomebrew();else if(id==Run)start();}return 0;
 case WM_TIMER:if(wp==Timer)poll();return 0;
 case WM_DESTROY:KillTimer(hwnd,Timer);if(child)TerminateProcess(child,1);closeH(child);closeH(reader);closeH(heldElf);DeleteObject(logbrush);for(auto [k,f]:fonts)DeleteObject(f);PostQuitMessage(0);return 0;
 }
 return DefWindowProcW(hwnd,m,wp,lp);
}
}
int WINAPI wWinMain(HINSTANCE inst,HINSTANCE,LPWSTR,int show){
 SetProcessDPIAware();std::vector<wchar_t> b(32768);DWORD n=GetModuleFileNameW(nullptr,b.data(),DWORD(b.size()));if(!n||n==b.size())return 2;
 base.assign(b.data(),n);base.resize(base.find_last_of(L"\\/")+1);
 WNDCLASSW cls{};cls.hInstance=inst;cls.lpfnWndProc=Window;cls.lpszClassName=L"CellseedNativeMenu";cls.hCursor=LoadCursorW(nullptr,IDC_ARROW);cls.hIcon=LoadIconW(nullptr,IDI_APPLICATION);if(!RegisterClassW(&cls))return 3;
 RECT r{0,0,W,H};AdjustWindowRectEx(&r,WS_OVERLAPPEDWINDOW,FALSE,0);RECT desktop{};SystemParametersInfoW(SPI_GETWORKAREA,0,&desktop,0);const int availableW=desktop.right-desktop.left,availableH=desktop.bottom-desktop.top;auto win=CreateWindowExW(0,cls.lpszClassName,L"Cellseed 0.29  |  Лаборатория эмуляции",WS_OVERLAPPEDWINDOW|WS_CLIPCHILDREN,CW_USEDEFAULT,CW_USEDEFAULT,availableW>0?std::min<int>(r.right-r.left,availableW):r.right-r.left,availableH>0?std::min<int>(r.bottom-r.top,availableH):r.bottom-r.top,nullptr,nullptr,inst,nullptr);if(!win)return 4;
 ShowWindow(win,show);UpdateWindow(win);MSG msg{};while(GetMessageW(&msg,nullptr,0,0)>0){if(!IsDialogMessageW(win,&msg)){TranslateMessage(&msg);DispatchMessageW(&msg);}}return int(msg.wParam);
}
