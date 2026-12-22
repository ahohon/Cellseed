// Native local QA: no shell, scripts, installers, network or input-supplied commands.
#include "qa_cases_051.hpp"
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#else
#include <cerrno>
#include <csignal>
#include <fcntl.h>
#include <sys/wait.h>
#include <unistd.h>
#endif
namespace fs=std::filesystem;
using namespace std::chrono_literals;
namespace {
constexpr auto limit=120s;
constexpr auto capture_limit=8u*1024u*1024u;
#ifdef _WIN32
std::wstring wide(std::string_view s){return {s.begin(),s.end()};} // fixed ASCII cases only
fs::path self(){std::wstring b(32768,L'\0');DWORD n=GetModuleFileNameW(nullptr,b.data(),DWORD(b.size()));if(!n||n>=b.size())throw std::runtime_error("cannot locate QA executable");b.resize(n);return b;}
unsigned long pid(){return GetCurrentProcessId();}
constexpr const char* suffix=".exe";
int launch(const fs::path& exe,const qa051::Case& c,const fs::path& root,const fs::path& log){
    SECURITY_ATTRIBUTES sa{sizeof(sa),nullptr,TRUE};
    HANDLE out=CreateFileW(log.c_str(),GENERIC_WRITE,FILE_SHARE_READ,&sa,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
    if(out==INVALID_HANDLE_VALUE)return -2;
    HANDLE in=CreateFileW(L"NUL",GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_WRITE,&sa,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);
    if(in==INVALID_HANDLE_VALUE){CloseHandle(out);return -2;}
    std::wstring cmd=L"\""+exe.wstring()+L"\"";
    for(std::size_t i=1;i<c.args.size();++i)cmd+=L" \""+wide(c.args[i])+L"\"";
    STARTUPINFOW si{};si.cb=sizeof(si);si.dwFlags=STARTF_USESTDHANDLES;si.hStdInput=in;si.hStdOutput=si.hStdError=out;
    PROCESS_INFORMATION pi{};
    BOOL ok=CreateProcessW(exe.c_str(),cmd.data(),nullptr,nullptr,TRUE,CREATE_NO_WINDOW,nullptr,root.c_str(),&si,&pi);
    CloseHandle(in);CloseHandle(out);if(!ok)return -2;
    CloseHandle(pi.hThread);
    const auto wait=WaitForSingleObject(pi.hProcess,DWORD(std::chrono::duration_cast<std::chrono::milliseconds>(limit).count()));
    DWORD code=0;int rc=-2;
    if(wait==WAIT_OBJECT_0 && GetExitCodeProcess(pi.hProcess,&code))rc=code<=0x7fffffffu?static_cast<int>(code):-3;
    else if(wait==WAIT_TIMEOUT){TerminateProcess(pi.hProcess,1);WaitForSingleObject(pi.hProcess,5000);rc=-1;}
    CloseHandle(pi.hProcess);return rc;
}
#else
fs::path self(){return fs::read_symlink("/proc/self/exe");} // Linux native builds
unsigned long pid(){return static_cast<unsigned long>(getpid());}
constexpr const char* suffix="";
int launch(const fs::path& exe,const qa051::Case& c,const fs::path& root,const fs::path& log){
    int out=open(log.c_str(),O_WRONLY|O_CREAT|O_EXCL|O_NOFOLLOW,0600);if(out<0)return -2;
    int in=open("/dev/null",O_RDONLY);if(in<0){close(out);return -2;}
    std::vector<std::string> strings{exe.string()};for(std::size_t i=1;i<c.args.size();++i)strings.emplace_back(c.args[i]);
    std::vector<char*> argv;for(auto& s:strings)argv.push_back(s.data());argv.push_back(nullptr);
    auto child=fork();if(child==0){if(chdir(root.c_str())||dup2(in,STDIN_FILENO)<0||dup2(out,STDOUT_FILENO)<0||dup2(out,STDERR_FILENO)<0)_exit(126);close(out);close(in);execv(exe.c_str(),argv.data());_exit(127);}
    close(out);close(in);if(child<0)return -2;
    auto end=std::chrono::steady_clock::now()+limit;int status=0;
    for(;;){auto r=waitpid(child,&status,WNOHANG);if(r==child)return WIFEXITED(status)?WEXITSTATUS(status):-3;if(r<0&&errno!=EINTR)return -2;
        if(std::chrono::steady_clock::now()>=end){kill(child,SIGKILL);while(waitpid(child,&status,0)<0&&errno==EINTR){}return -1;}std::this_thread::sleep_for(20ms);}
}
#endif
bool regular(const fs::path& p){return fs::is_regular_file(fs::symlink_status(p));}
fs::path logdir(const fs::path& root){
    auto logs=root/"qa-logs";
    fs::create_directory(logs);if(!fs::is_directory(fs::symlink_status(logs)))throw std::runtime_error("qa-logs is not a real directory");
    auto tick=std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count();
    for(unsigned i=0;i<100;++i){auto p=logs/("run-"+std::to_string(tick)+"-"+std::to_string(pid())+"-"+std::to_string(i));if(fs::create_directory(p))return p;}
    throw std::runtime_error("cannot create unique log directory");
}
}
int main(int argc,char**){
    try{
        if(argc!=1)throw std::runtime_error("QA accepts no arguments");
        const auto root=fs::canonical(self()).parent_path();
        const auto logs=logdir(root);std::ofstream summary(logs/"summary.txt",std::ios::out|std::ios::binary);
        if(!summary)throw std::runtime_error("cannot create summary log");
        std::size_t passed=0;
        for(const auto& c:qa051::cases){
            auto exe=root/(std::string(c.args.front())+suffix);
            auto log=logs/(std::string(c.name)+".log");
            int code=-2;std::string why;
            if(!regular(exe))why="missing executable";
            for(auto arg:c.args)if(arg.size()>4&&arg.substr(arg.size()-4)==".elf"&&!regular(root/std::string(arg)))why="missing fixture";
            if(why.empty())code=launch(exe,c,root,log);
            if(why.empty()&&code!=c.expected_exit)why="unexpected exit";
            if(why.empty()){
                if(!regular(log)||fs::file_size(log)>capture_limit)why="missing or oversized log";
                else {std::ifstream in(log,std::ios::binary);if(!in)why="cannot read log";
                    else {std::string body((std::istreambuf_iterator<char>(in)),{});
                        for(auto marker:c.required)if(body.find(marker)==std::string::npos)why="missing required marker";
                        for(auto marker:c.forbidden)if(body.find(marker)!=std::string::npos)why="forbidden marker";
                        if(c.exact_output){
                            // Windows text streams may emit CRLF. Normalize only
                            // that pair; reject all extra output (including stderr).
                            std::string normalized,expected;
                            for(std::size_t n=0;n<body.size();++n){
                                if(body[n]=='\r' && n+1<body.size() && body[n+1]=='\n')continue;
                                normalized+=body[n];
                            }
                            for(auto line:c.required){expected+=line;expected+='\n';}
                            if(normalized!=expected)why="unexpected exact output";
                        }}}
            }
            const bool pass=why.empty();passed+=pass;
            std::string line=std::string(pass?"PASS ":"FAIL ")+c.name+" exit="+std::to_string(code)+" expected="+std::to_string(c.expected_exit)+(pass?"":" ["+why+"]");
            std::cout<<line<<'\n';summary<<line<<'\n';summary.flush();
            if(!summary)throw std::runtime_error("cannot write summary");
        }
        auto total="PASS "+std::to_string(passed)+"/"+std::to_string(qa051::cases.size());
        std::cout<<total<<'\n';summary<<total<<'\n';summary.flush();
        return summary&&passed==qa051::cases.size()?0:1;
    }catch(const std::exception& e){std::cerr<<"QA error: "<<e.what()<<'\n';return 2;}
}
