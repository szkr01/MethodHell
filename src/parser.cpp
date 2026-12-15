#include "ast.hpp"
#include <cctype>
#include <fstream>
#include <sstream>
#include <unordered_set>
#include <unordered_map>
namespace mh {
std::string read_file(const std::string& name) {
    std::ifstream f(name, std::ios::binary);
    if (!f) throw std::runtime_error("cannot read " + name);
    std::ostringstream out;
    out << f.rdbuf();
    return out.str();
}
namespace {
enum class K { End, Id, Int, Float, Str, Lp, Rp, Lb, Rb, Dot, Comma, Arrow, Semicolon };
struct Token { K k; std::string text; Loc loc; };
bool digit(char c) { return c >= '0' && c <= '9'; }
bool alpha(char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_'; }
void utf8(std::string& out, uint32_t c) {
    if (c < 0x80) out += char(c);
    else if (c < 0x800) { out += char(0xc0 | (c >> 6)); out += char(0x80 | (c & 63)); }
    else if (c < 0x10000) { out += char(0xe0 | (c >> 12)); out += char(0x80 | ((c >> 6)&63)); out += char(0x80 | (c&63)); }
    else { out += char(0xf0 | (c >> 18)); out += char(0x80 | ((c >> 12)&63)); out += char(0x80 | ((c >> 6)&63)); out += char(0x80 | (c&63)); }
}
class Lexer {
    std::string_view s; size_t i = 0; Loc loc;
    char peek(size_t n=0) const { return i+n<s.size()?s[i+n]:'\0'; }
    char take() {
        if(i==s.size()) throw Error(loc,"unexpected end of source");
        char c=s[i++]; if(c=='\n'){++loc.line;loc.col=1;}else ++loc.col; return c;
    }
    uint32_t hex4() {
        uint32_t v=0;
        for(int j=0;j<4;j++){char c=take(); int d=digit(c)?c-'0':c>='a'&&c<='f'?c-'a'+10:c>='A'&&c<='F'?c-'A'+10:-1;
            if(d<0)throw Error(loc,"invalid Unicode escape");
            v=v*16+unsigned(d);}
        return v;
    }
public:
    Lexer(std::string_view s_,std::string file):s(s_),loc{std::move(file),1,1}{}
    std::vector<Token> run() {
        std::vector<Token> t;
        while(i<s.size()){
            char c=peek();
            if(c==' '||c=='\t'||c=='\r'||c=='\n'){take();continue;}
            if(c=='/'&&peek(1)=='/'){while(i<s.size()&&peek()!='\n')take();continue;}
            if(c=='/'&&peek(1)=='*'){Loc begin=loc;take();take();while(i<s.size()&&!(peek()=='*'&&peek(1)=='/'))take();if(i==s.size())throw Error(begin,"unterminated comment");take();take();continue;}
            Loc at=loc;size_t begin=i;
            if(alpha(c)){while(alpha(peek())||digit(peek()))take();t.push_back({K::Id,std::string(s.substr(begin,i-begin)),at});continue;}
            if(digit(c)||(c=='-'&&digit(peek(1)))){
                if(c=='-')take();
                if(peek()=='0'){take();if(digit(peek()))throw Error(at,"leading zero");}else while(digit(peek()))take();
                bool fp=false;
                if(peek()=='.'&&digit(peek(1))){fp=true;take();while(digit(peek()))take();}
                if(peek()=='e'||peek()=='E'){fp=true;take();if(peek()=='+'||peek()=='-')take();if(!digit(peek()))throw Error(at,"invalid exponent");while(digit(peek()))take();}
                t.push_back({fp?K::Float:K::Int,std::string(s.substr(begin,i-begin)),at});continue;
            }
            if(c=='"'){
                take();std::string value;
                while(peek()!='"'){
                    if(i==s.size())throw Error(at,"unterminated string");
                    char x=take();if((unsigned char)x<32||x==127)throw Error(loc,"control character in string");
                    if(x!='\\'){value+=x;continue;}
                    x=take();switch(x){
                        case 'n':value+='\n';break;case 'r':value+='\r';break;case 't':value+='\t';break;case '0':value+='\0';break;case '\\':case '"':value+=x;break;
                        case 'u':{auto u=hex4();if(u>=0xd800&&u<=0xdbff){if(take()!='\\'||take()!='u')throw Error(at,"unpaired surrogate");auto low=hex4();if(low<0xdc00||low>0xdfff)throw Error(at,"unpaired surrogate");u=0x10000+((u-0xd800)<<10)+(low-0xdc00);}else if(u>=0xdc00&&u<=0xdfff)throw Error(at,"unpaired surrogate");utf8(value,u);break;}
                        default:throw Error(at,"unknown string escape");
                    }
                }
                take();t.push_back({K::Str,std::move(value),at});continue;
            }
            take();K k;
            switch(c){
                case '(':k=K::Lp;break;case ')':k=K::Rp;break;
                case '[':k=K::Lb;break;case ']':k=K::Rb;break;
                case '.':k=K::Dot;break;case ',':k=K::Comma;break;case ';':k=K::Semicolon;break;
                case '=':if(peek()=='>'){take();k=K::Arrow;break;}[[fallthrough]];
                default:throw Error(at,"unexpected character");
            }
            t.push_back({k,std::string(s.substr(begin,i-begin)),at});
        }
        t.push_back({K::End,"",loc});return t;
    }
};
class Parser {
    std::vector<Token> t; size_t p=0; std::vector<size_t> partner;
    const Token& cur() const {return t[p];}
    bool at(K k)const{return cur().k==k;}
    bool eat(K k){if(!at(k))return false;++p;return true;}
    Token need(K k,const char* message){if(!at(k))throw Error(cur().loc,message);return t[p++];}
    E node(Kind k,Loc loc,std::string text={}){auto e=std::make_shared<Expr>();e->kind=k;e->loc=std::move(loc);e->text=std::move(text);return e;}
    Pattern pattern(std::unordered_set<std::string>& used){
        if(at(K::Id)){auto v=t[p++];if(v.text=="Hell"||v.text=="true"||v.text=="false")throw Error(v.loc,"reserved binding");if(v.text!="_"&&!used.insert(v.text).second)throw Error(v.loc,"duplicate binding "+v.text); return {v.loc,v.text,{},false};}
        auto v=need(K::Lb,"expected binding");Pattern r{v.loc,"",{},true};if(at(K::Rb))throw Error(cur().loc,"empty pattern");
        do{if(at(K::Rb))break;r.parts.push_back(pattern(used));}while(eat(K::Comma));
        need(K::Rb,"expected ]");return r;
    }
    bool lambda()const{
        if(at(K::Id)&&t[p+1].k==K::Arrow)return true;
        return at(K::Lp)&&partner[p]!=size_t(-1)&&t[partner[p]+1].k==K::Arrow;
    }
    std::vector<E> args(K end){std::vector<E> a;if(!at(end)){do {if(at(end))break;a.push_back(expr());}while(eat(K::Comma));}need(end,"expected closing delimiter");return a;}
    E primary(){
        auto v=cur();
        if(eat(K::Lp)){auto r=expr();need(K::Rp,"expected )");return r;}
        if(eat(K::Lb)){auto r=node(Kind::Array,v.loc);r->args=args(K::Rb);return r;}
        if(eat(K::Id))return node(v.text=="true"||v.text=="false"?Kind::Boolean:Kind::Id,v.loc,v.text);
        if(eat(K::Int))return node(Kind::Integer,v.loc,v.text);
        if(eat(K::Float))return node(Kind::Float,v.loc,v.text);
        if(eat(K::Str))return node(Kind::String,v.loc,v.text);
        throw Error(v.loc,"expected expression");
    }
    E expr(){
        auto l=cur().loc;
        if(lambda()){
            auto e=node(Kind::Lambda,l);std::unordered_set<std::string> used;
            if(eat(K::Lp)){if(!at(K::Rp))do{if(at(K::Rp))break;e->patterns.push_back(pattern(used));}while(eat(K::Comma));need(K::Rp,"expected )");}
            else e->patterns.push_back(pattern(used));
            need(K::Arrow,"expected =>");e->body=expr();return e;
        }
        auto e=primary();
        while(eat(K::Dot)){
            auto n=need(K::Id,"expected method name");need(K::Lp,"expected (");
            auto r=node(Kind::Call,n.loc,n.text);r->receiver=e;r->args=args(K::Rp);e=r;
        }
        return e;
    }
public:
    explicit Parser(std::vector<Token> v):t(std::move(v)),partner(t.size(),size_t(-1)){
        std::vector<size_t> stack;
        for(size_t i=0;i<t.size();i++){
            if(t[i].k==K::Lp||t[i].k==K::Lb)stack.push_back(i);
            if(t[i].k==K::Rp||t[i].k==K::Rb){
                if(stack.empty()||((t[stack.back()].k==K::Lp)!=(t[i].k==K::Rp)))throw Error(t[i].loc,"unmatched delimiter");
                partner[stack.back()]=i;stack.pop_back();
            }
        }
        if(!stack.empty())throw Error(t[stack.back()].loc,"unclosed delimiter");
    }
    E run(){auto e=expr();eat(K::Semicolon);need(K::End,"expected end of program");return e;}
};
}
E parse(std::string_view s,const std::string& name){
    for(size_t i=0;i<s.size();){
        unsigned char c=s[i++];if(c<0x80)continue;
        int n=c>=0xc2&&c<=0xdf?1:c>=0xe0&&c<=0xef?2:c>=0xf0&&c<=0xf4?3:0;
        if(!n||i+size_t(n)>s.size())throw Error({name,1,1},"invalid UTF-8");
        uint32_t u=c&((1u<<(6-n))-1);
        for(int j=0;j<n;j++){unsigned char d=s[i++];if((d&192)!=128)throw Error({name,1,1},"invalid UTF-8");u=(u<<6)|(d&63);}
        if((n==1&&u<0x80)||(n==2&&u<0x800)||(n==3&&u<0x10000)||u>0x10ffff||(u>=0xd800&&u<=0xdfff))throw Error({name,1,1},"invalid UTF-8");
    }
    return Parser(Lexer(s,name).run()).run();
}
}
