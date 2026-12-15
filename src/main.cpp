#include "compiler.hpp"
#include <chrono>
#include <array>
#include <cstdlib>
#include <cstdint>
#include <cerrno>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>
#ifdef _WIN32
#include <windows.h>
#include <process.h>
#else
#include <sys/wait.h>
#include <unistd.h>
#endif
namespace fs=std::filesystem;
static int command(const std::vector<std::string>& args){
    std::vector<const char*> argv;for(const auto& arg:args)argv.push_back(arg.c_str());argv.push_back(nullptr);
#ifdef _WIN32
    return int(_spawnvp(_P_WAIT,argv[0],argv.data()));
#else
    pid_t pid=fork();
    if(pid<0)return 1;
    if(pid==0){execvp(argv[0],const_cast<char* const*>(argv.data()));_exit(127);}
    int status=0;
    while(waitpid(pid,&status,0)<0){if(errno!=EINTR)return 1;}
    if(WIFEXITED(status))return WEXITSTATUS(status);
    return 1;
#endif
}
static void write_file(const fs::path& p,const std::string& s){
    std::ofstream f(p,std::ios::binary|std::ios::trunc);
    if(!f||!(f<<s))throw std::runtime_error("cannot write "+p.string());
}
static void help(){
    std::cout<<"Method Hell compiler\n"
      "hellc check source.hell [-I directory]\n"
      "hellc build source.hell [-o output] [--emit-c] [--cc compiler] [--target x86_64-{linux,windows}]\n"
      "hellc run source.hell [--cc compiler]\n";
}
int main(int argc,char** argv){
    if(argc==1||std::string(argv[1])=="--help"||std::string(argv[1])=="-h"){help();return 0;}
    if(std::string(argv[1])=="--version"||std::string(argv[1])=="-V"){std::cout<<"hellc 0.1.0\n";return 0;}
    try{
        std::string mode=argv[1];if(mode!="check"&&mode!="build"&&mode!="run")throw std::runtime_error("unknown command: "+mode);
        fs::path input,output;std::string target,cc;bool emit_c=false;std::vector<fs::path> search;
        for(int i=2;i<argc;i++){
            std::string a=argv[i];auto next=[&](){if(++i==argc)throw std::runtime_error("missing argument for "+a);return std::string(argv[i]);};
            if(a=="-o")output=next();else if(a=="--emit-c")emit_c=true;else if(a=="--target")target=next();else if(a=="--cc")cc=next();else if(a=="-I")search.emplace_back(next());else if(a.starts_with("-"))throw std::runtime_error("unknown option "+a);else if(input.empty())input=a;else throw std::runtime_error("multiple input files");
        }
        if(input.empty())throw std::runtime_error("missing source file");
        if(emit_c&&mode!="build")throw std::runtime_error("--emit-c requires build");
        if(!target.empty()&&target!="x86_64-linux"&&target!="x86_64-windows")throw std::runtime_error("unsupported target "+target);
        auto source=mh::compile(fs::absolute(input),search);
        if(mode=="check")return 0;
#ifdef _WIN32
        bool win=target!="x86_64-linux";
#else
        bool win=target=="x86_64-windows";
#endif
        if(output.empty()){output=input.stem();if(emit_c)output+=".c";else if(win)output+=".exe";}
        if(emit_c){write_file(output,source);return 0;}
#ifdef _WIN32
        if(mode=="run"&&!win)throw std::runtime_error("cannot run a Linux target on Windows");
#else
        if(mode=="run"&&win)throw std::runtime_error("cannot run a Windows target on Linux");
#endif
        if(cc.empty()){
            if(const char* e=std::getenv("CC"); e&&target.empty())cc=e;
            else {
#ifdef _WIN32
                cc=win?"gcc":"x86_64-linux-gnu-gcc";
#else
                cc=win?"x86_64-w64-mingw32-gcc":"cc";
#endif
            }
        }
        auto suffix=std::chrono::steady_clock::now().time_since_epoch().count();
        auto dir=fs::temp_directory_path()/("hellc-"+std::to_string(suffix));
        fs::create_directory(dir);
        struct Cleanup{fs::path p;~Cleanup(){std::error_code ec;fs::remove_all(p,ec);}} cleanup{dir};
        auto cfile=dir/"program.c";auto exe=dir/(win?"program.exe":"program");
        write_file(cfile,source);
        int status=command({cc,"-std=c11","-O2","-m64","-ffp-contract=off",cfile.string(),"-lm","-o",exe.string()});
        if(status)throw std::runtime_error("native C compilation failed (exit "+std::to_string(status)+")");
        std::ifstream binary(exe,std::ios::binary);
        std::array<unsigned char,64> h{};
        binary.read(reinterpret_cast<char*>(h.data()),h.size());
        bool valid=false;
        if(binary&&win&&h[0]=='M'&&h[1]=='Z'){
            auto pos=uint32_t(h[60])|(uint32_t(h[61])<<8)|(uint32_t(h[62])<<16)|(uint32_t(h[63])<<24);
            binary.seekg(pos);binary.read(reinterpret_cast<char*>(h.data()),26);
            valid=binary&&h[0]=='P'&&h[1]=='E'&&!h[2]&&!h[3]&&h[4]==0x64&&h[5]==0x86&&h[24]==0x0b&&h[25]==2;
        }else if(binary&&!win)valid=h[0]==0x7f&&h[1]=='E'&&h[2]=='L'&&h[3]=='F'&&h[4]==2&&h[5]==1&&h[18]==0x3e&&!h[19];
        binary.close();
        if(!valid)throw std::runtime_error("C compiler did not produce a binary for the requested x86-64 target");
        if(mode=="run")return command({exe.string()});
        fs::copy_file(exe,output,fs::copy_options::overwrite_existing);
#ifndef _WIN32
        fs::permissions(output,fs::status(exe).permissions());
#endif
        return 0;
    }catch(const std::exception& e){std::cerr<<"hellc: "<<e.what()<<"\n";return 1;}
}
