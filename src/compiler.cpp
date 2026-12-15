#include "compiler.hpp"
#include "ast.hpp"
#include "runtime.hpp"
#include <algorithm>
#include <charconv>
#include <filesystem>
#include <functional>
#include <limits>
#include <map>
#include <set>
#include <sstream>
#include <unordered_map>
#include <unordered_set>
#include <utility>
namespace mh {
namespace {
enum K { UNIT, NEVER, INT, UINT, WIDE, FLOAT, BOOL, STR, ARRAY, CELL, TUPLE, OPTION, RESULT, RECORD };
struct Type { K k; std::string name; std::vector<int> args; std::vector<std::string> fields; std::string base; std::vector<int> generic; };
struct Region { int id; std::string ptr; };
struct Closure;
struct Value {
    int type=-1; std::string code; std::set<int> roots; int owner=-1;
    std::shared_ptr<Closure> fn; std::string ns;
    bool data()const{return type>=0;}
};
using Env=std::map<std::string,Value>;
struct FnDecl {
    std::string module,name,receiver; std::vector<std::string> params; std::string result;
    E lambda; bool recursive=false, exported=false;
};
struct RecordDecl {
    std::string module,name;std::vector<std::string> params,names,types;bool exported=false;
};
struct Module {
    std::string name;std::filesystem::path path;E root,entry;
    std::map<std::string,RecordDecl> records;
    std::map<std::string,FnDecl> funcs,methods;
    std::set<std::string> exports;
};
struct Check {
    std::set<int> formal; std::vector<std::pair<int,int>> constraints;
    bool recursive=false; int dst=-1;
};
struct Context {
    std::string* out; Env env; Region cur;
    std::string module; std::map<std::string,int> subs;
    std::shared_ptr<Check> check;
};
struct Closure {
    E e; Env env; std::string module;std::map<std::string,int> subs;
    std::vector<int> rec_args; int rec_result=-1; std::vector<int> static_args; int static_result=-1;
    std::string key; bool recursive=false;
};
struct Special {
    std::string name,proto,body;
    int result=-1, dst=-1, cur=-1, result_owner=-1;
    std::vector<int> types,roots;
    std::set<int> result_roots;
    std::vector<std::pair<int,int>> constraints;
    bool active=false,recursive=false;
};
std::string quote(std::string_view s){
    std::string out="\"";for(unsigned char c:s){
        if(c=='"'||c=='\\'){out+='\\';out+=char(c);}
        else if(c>=32&&c<127)out+=char(c);
        else{out+='\\';out+=char('0'+(c>>6));out+=char('0'+((c>>3)&7));out+=char('0'+(c&7));}
    }return out+"\"";
}
std::string sl(std::string_view s){return "str_lit("+quote(s)+","+std::to_string(s.size())+")";}
std::string cat(const std::vector<std::string>& v,std::string_view sep=","){
    std::string out;for(size_t i=0;i<v.size();i++){if(i)out+=sep;out+=v[i];}return out;
}
struct TypeSyntax { std::string name; std::vector<TypeSyntax> args; };
class TypeParser{
    std::string_view s;size_t p=0;
    void ws(){while(p<s.size()&&std::isspace((unsigned char)s[p]))p++;}
    bool eat(char c){ws();if(p<s.size()&&s[p]==c){p++;return true;}return false;}
    [[noreturn]] void bad(){throw std::runtime_error("invalid type: "+std::string(s));}
    TypeSyntax type(){ws();size_t b=p;while(p<s.size()&&(std::isalnum((unsigned char)s[p])||s[p]=='_'||s[p]=='$'||s[p]=='.'))p++;
        if(p==b)bad();
        TypeSyntax t{std::string(s.substr(b,p-b)),{}};
        if(t.name=="Fn"){if(!eat('('))bad();if(!eat(')')){do{t.args.push_back(type());}while(eat(','));if(!eat(')'))bad();}if(!eat('-')||!eat('>'))bad();t.args.push_back(type());}
        else if(eat('<')){if(!eat('>')){do{t.args.push_back(type());}while(eat(','));if(!eat('>'))bad();}}
        return t;
    }
public:
    explicit TypeParser(std::string_view s):s(s){}
    TypeSyntax run(){auto t=type();ws();if(p!=s.size())bad();return t;}
};
bool legal_id(const std::string& n){
    if(n.empty()||n=="Hell"||n=="true"||n=="false"||n=="_")return false;
    auto alpha=[](char c){return (c>='a'&&c<='z')||(c>='A'&&c<='Z')||c=='_';};
    if(!alpha(n[0]))return false;
    for(char c:n)if(!alpha(c)&&!(c>='0'&&c<='9'))return false;
    return true;
}
bool bound(const TypeSyntax& s,const std::map<std::string,int>& sub){if(s.name.starts_with("$"))return sub.contains(s.name);for(auto& a:s.args)if(!bound(a,sub))return false;return true;}
class Compiler {
    std::filesystem::path entry;std::vector<std::filesystem::path> search;
    std::vector<Type> types;
    std::map<std::string,int> interned;
    std::map<std::string,Module> modules;
    std::set<std::string> loading,record_loading;
    std::map<std::string,Special> specials;
    std::vector<std::string> active_calls;
    std::vector<std::vector<int>> edges{{}};
    unsigned serial=0;
    std::string maincode;
    const Loc internal{"<compiler>",1,1};

    [[noreturn]] void err(const Loc& l,const std::string& s){throw Error(l,s);}
    std::string id(std::string_view prefix="v"){return std::string(prefix)+std::to_string(++serial);}
    void emit(Context& c,const std::string& s){*c.out+=s+"\n";}
    int root(){edges.emplace_back();return (int)edges.size()-1;}
    void relation(int a,int b){if(a>=0&&b>=0&&a!=b)edges[a].push_back(b);}
    bool outlives(int a,int b) {
        if(a==0||a==b)return true;
        if(a<0||b<0)return false;
        std::vector<int> work{a};std::unordered_set<int> seen;
        while(!work.empty()){int u=work.back();work.pop_back();if(!seen.insert(u).second)continue;for(int v:edges[u]){if(v==b)return true;work.push_back(v);}}
        return false;
    }
    void require(Context& c,int a,int b,const Loc& l){
        if(outlives(a,b))return;
        if(c.check&&!c.check->recursive&&c.check->formal.contains(a)&&c.check->formal.contains(b)){
            c.check->constraints.emplace_back(a,b);relation(a,b);return;
        }
        err(l,"region lifetime violation: value would outlive its storage (use copy())");
    }
    void fits(Context& c,const Value& v,Region d,const Loc& l) {
        if(!v.data())err(l,"static function or namespace cannot escape");
        for(int r:v.roots)require(c,r,d.id,l);
    }
    Region child(Context& c){int u=root();relation(c.cur.id,u);std::string n=id("r");emit(c,"Region "+n+"={0};");return {u,"&"+n};}
    void drop_region(Context& c,Region r){emit(c,"drop("+r.ptr+");");}
    int add_type(K k,std::string name,std::vector<int> args={},std::vector<std::string> fields={}){
        std::string key=name+"<";for(int a:args)key+=std::to_string(a)+",";key+=">";
        if(auto it=interned.find(key);it!=interned.end())return it->second;
        for(int x:args)if(x==NEVER)throw std::runtime_error("Never cannot be stored");
        int t=(int)types.size();types.push_back({k,std::move(name),std::move(args),std::move(fields),{}, {}});interned[key]=t;return t;
    }
    int array(int e){return add_type(ARRAY,"Array",{e});}
    int cell(int e){return add_type(CELL,"Cell",{e});}
    int option(int e){return add_type(OPTION,"Option",{e});}
    int result(int x,int y){return add_type(RESULT,"Result",{x,y});}
    int tuple(std::vector<int> v){return v.empty()?UNIT:add_type(TUPLE,"Tuple",std::move(v));}
    std::string ct(int t) {
        switch(types.at(t).k){
            case UNIT:return "Unit";case NEVER:return "Unit";case INT:return "I";case UINT:return "U";case WIDE:return "X";case FLOAT:return "F";case BOOL:return "bool";case STR:return "S";case ARRAY:return "Arr*";case CELL:return "Cell*";default:return "T"+std::to_string(t);
        }
    }
    std::string tn(int t){
        Type x=types.at(t);if(x.k==RECORD)return x.name;
        if(x.args.empty())return x.name;
        std::vector<std::string> a;for(int i:x.args)a.push_back(tn(i));return x.name+"<"+cat(a)+">";
    }
    bool dynamic(int t){auto x=types[t];if(x.k==STR||x.k==ARRAY||x.k==CELL)return true;for(int a:x.args)if(dynamic(a))return true;return false;}
    bool handle(int t){return t>=0&&(types[t].k==ARRAY||types[t].k==CELL);}
    bool numeric(int t){auto k=types[t].k;return k==INT||k==UINT||k==WIDE||k==FLOAT;}
    bool integral(int t){return t==INT||t==UINT||t==WIDE;}
    std::set<int> merge(std::set<int> a,const std::set<int>& b){a.insert(b.begin(),b.end());return a;}
    Value raw(int t,std::string code,std::set<int> roots={},int owner=-1){return {t,std::move(code),std::move(roots),owner,{},{}};}
    Value temp(Context& c,int t,std::string x,std::set<int> roots={},int owner=-1){
        if(t==NEVER)return raw(NEVER,"");
        std::string v=id();emit(c,ct(t)+" "+v+" = "+x+";");return raw(t,v,std::move(roots),owner);
    }
    Value unit(){return raw(UNIT,"UNIT");}
    Value ns(std::string name){Value v;v.ns=std::move(name);return v;}
    Value closure(Context& c,const E& e){Value v;v.fn=std::make_shared<Closure>();v.fn->e=e;v.fn->env=c.env;v.fn->module=c.module;v.fn->subs=c.subs;v.fn->key=id("lambda");return v;}
    Value data(Value v,const Loc& l){if(!v.data()||v.type==NEVER)err(l,"expected runtime value");return v;}
    void type_is(const Value& v,int t,const Loc& l){if(v.type!=t&&v.type!=NEVER)err(l,"expected "+tn(t)+", got "+(v.data()?tn(v.type):"static value"));}
    int unify(int a,int b,const Loc& l){if(a==NEVER)return b;if(b==NEVER)return a;if(a!=b)err(l,"incompatible branch types "+tn(a)+" and "+tn(b));return a;}
    Region owner(Context& c,Value& v){
        if(!handle(v.type))err(internal,"internal owner type");
        if(v.owner<0){
            int r=root();relation(r,c.cur.id);
            if(v.roots.size()==1)relation(r,*v.roots.begin());
            v.owner=r;v.roots={r};
        }
        return {v.owner,v.code+"->owner"};
    }
    Value extract(Context& c,int t,std::string s,const Value& from){
        return temp(c,t,std::move(s),dynamic(t)?from.roots:std::set<int>{});
    }
    std::string literal_str(const E& e){if(e->kind!=Kind::String)err(e->loc,"expected string literal");return e->text;}
    std::vector<std::string> literal_strings(const E& e){
        if(e->kind!=Kind::Array)err(e->loc,"expected literal array");
        std::vector<std::string> r;for(auto &x:e->args)r.push_back(literal_str(x));return r;
    }
    size_t literal_index(const E& e){
        if(e->kind!=Kind::Integer||e->text[0]=='-')err(e->loc,"expected non-negative integer literal");
        size_t n=0;auto [p,ec]=std::from_chars(e->text.data(),e->text.data()+e->text.size(),n);if(ec!=std::errc())err(e->loc,"index out of range");return n;
    }
    void arity(const E& e,size_t n){if(e->args.size()!=n)err(e->loc,"expected "+std::to_string(n)+" arguments to "+e->text);}
    std::vector<E> chain(const E& e){if(e->kind!=Kind::Call)return {e};auto r=chain(e->receiver);r.push_back(e);return r;}
    std::string qualified(std::string module,std::string name){return module=="@main"?name:module+"."+name;}
    void load_module(const std::string& name,const Loc& l);
    void register_module(Module& m);
    void validate_declarations(Module& m);
    void validate_names(const E& e,std::set<std::string> env);
    void validate_concrete(Context& c);
    RecordDecl& record_decl(const std::string& name,const std::string& module,const Loc& l);
    int resolve(const TypeSyntax& s,const std::string& module,const std::map<std::string,int>& subs,const Loc& l);
    int parse_type(const std::string& s,Context& c,const Loc& l){return resolve(TypeParser(s).run(),c.module,c.subs,l);}
    void match_type(const TypeSyntax& s,int actual,const std::string& module,std::map<std::string,int>& subs,const Loc& l);
    Value invoke(Context& c,Value f,std::vector<Value> args,Region d,const Loc& l,int expected=-1,bool spread=false);
    Value call_named(Context& c,FnDecl& decl,std::vector<Value> args,Region d,const Loc& l);
    Value call_special(Context& c,const std::string& key,E lambda,std::string module,std::map<std::string,int> subs,std::vector<Value> args,int ret,bool rec,Region d,const Loc& l,Env capture={},std::vector<std::string> capture_names={});
    Value eval(Context& c,const E& e,Region d,int expected=-1);
    Value call(Context& c,const E& e,Region d,int expected);
    Value rootcall(Context& c,const E& e,Region d,int expected,const std::string& space);
    Value method(Context& c,const E& e,Value v,Region d,int expected);
    Value binding(Context& c,const E& e,Region d,int expected,bool root_form);
    Value conditional(Context& c,Value cond,Value yes,Value no,Region d,const Loc& l,int expected=-1);
    Value array_method(Context& c,const E& e,Value v,Region d,int expected);
    Value string_method(Context& c,const E& e,Value v,Region d);
    Value union_method(Context& c,const E& e,Value v,Region d,int expected);
    Value collection(Context& c,const E& e,Region d);
    Value math(Context& c,const E& e,Region d);
    Value numeric_method(Context& c,const E& e,Value v,Region d);
    Value loop(Context& c,const E& e,Value v,Region d,bool state);
    void bind(Context& c,const Pattern& p,Value v);
    std::string generate_support();
    Value read_index(Context& c,Value a,Value i,const Loc& l){
        type_is(i,INT,l);int t=types[a.type].args[0];std::string n=id();emit(c,ct(t)+" "+n+"; array_get("+a.code+","+i.code+",&"+n+");");
        return raw(t,n,dynamic(t)?a.roots:std::set<int>{});
    }
    void push(Context& c,Value a,Value v,const Loc& l){type_is(v,types[a.type].args[0],l);fits(c,v,owner(c,a),l);auto tmp=temp(c,v.type,v.code,v.roots,v.owner);emit(c,"push_raw("+a.code+",&"+tmp.code+");");}
    Value new_array(Context& c,int elem,Region r,std::string n="0"){
        return temp(c,array(elem),"array_new("+r.ptr+", sizeof("+ct(elem)+"),"+n+")",{r.id},r.id);
    }
    Value construct(Context& c,int t,const std::vector<Value>& values,Region d,const Loc& l){
        if(t==UNIT)return unit();
        std::vector<std::string> fields;std::set<int> roots;
        for(size_t i=0;i<values.size();i++){const auto& v=values[i];fits(c,v,d,l);fields.push_back(".f"+std::to_string(i)+"="+v.code);roots=merge(roots,v.roots);}
        return temp(c,t,"("+ct(t)+"){"+cat(fields)+"}",roots);
    }
    Value result_case(Context& c,int t,bool tag,Value v,Region d,const Loc& l){
        if(v.data()){fits(c,v,d,l);return temp(c,t,"("+ct(t)+"){.tag="+(tag?"true":"false")+", .f"+std::string(tag?"0":"1")+"="+v.code+"}",v.roots);}
        return temp(c,t,"("+ct(t)+"){.tag="+(tag?"true":"false")+"}");
    }
    Value integer(Context&,const E& e,int expected){
        int t=integral(expected>=0?expected:INT)?(expected>=0?expected:INT):INT;
        std::string s=e->text;bool neg=s[0]=='-';size_t start=neg?1:0;
        // Decimal accumulation in a two-limb integer; host C++ uses the same extension as the C backend.
        __uint128_t max=t==UINT?(__uint128_t)UINT64_MAX:t==WIDE?(((__uint128_t)1<<127)-!neg):((__uint128_t)INT64_MAX+neg);
        if(neg&&t==UINT)err(e->loc,"negative UInt literal");
        __uint128_t num=0;for(size_t i=start;i<s.size();i++){unsigned d=s[i]-'0';if(num>(max-d)/10)err(e->loc,"integer literal out of range");num=num*10+d;}
        if(neg)num=0-num;
        std::string expr;
        if(t==WIDE)expr="x_from(((UX)UINT64_C("+std::to_string((uint64_t)(num>>64))+")<<64)|UINT64_C("+std::to_string((uint64_t)num)+"))";
        else if(t==INT)expr="i_from(UINT64_C("+std::to_string((uint64_t)num)+"))";
        else expr="UINT64_C("+std::to_string((uint64_t)num)+")";
        return raw(t,expr);
    }
    Value getarg(Context& c,const E& e,size_t i,Region r,int t=-1){
        if(i>=e->args.size())err(e->loc,"missing argument");
        auto v=eval(c,e->args[i],r,t);if(t>=0)type_is(v,t,e->args[i]->loc);
        if(v.type==NEVER&&t>=0&&t!=NEVER)return raw(t,"("+ct(t)+"){0}");
        return v;
    }
public:
    Compiler(std::filesystem::path p,std::vector<std::filesystem::path> paths):entry(std::move(p)),search(std::move(paths)){
        // Ordering of primitive IDs is the enum ordering.
        for(auto [k,n]:std::vector<std::pair<K,std::string>>{{UNIT,"Unit"},{NEVER,"Never"},{INT,"Int"},{UINT,"UInt"},{WIDE,"Int128"},{FLOAT,"Float"},{BOOL,"Bool"},{STR,"String"}})add_type(k,n);
        search.insert(search.begin(),entry.parent_path());
    }
    std::string run();
};
void Compiler::load_module(const std::string& name,const Loc& l){
    if(name=="math"||name=="collections")return;
    if(loading.contains(name))err(l,"cyclic module import: "+name);
    if(modules.contains(name))return;
    std::string path;
    bool part=true;
    for(char ch:name){if(ch=='.'){if(part)err(l,"invalid module name");path+='/';part=true;}
        else if((ch>='a'&&ch<='z')||(ch>='A'&&ch<='Z')||ch=='_'||(!part&&ch>='0'&&ch<='9')){path+=ch;part=false;}else err(l,"invalid module name");}
    if(part)err(l,"invalid module name");
    std::vector<std::filesystem::path> found;
    for(auto& base:search){auto p=base/(path+".hell");if(std::filesystem::is_regular_file(p)&&std::find(found.begin(),found.end(),p)==found.end())found.push_back(p);}
    if(found.size()!=1)err(l,found.empty()?"module not found: "+name:"ambiguous module: "+name);
    loading.insert(name);Module m;m.name=name;m.path=found[0];m.root=parse(read_file(m.path.string()),m.path.string());
    modules.emplace(name,std::move(m));register_module(modules.at(name));loading.erase(name);
}
void Compiler::register_module(Module& m){
    auto c=chain(m.root);
    bool is_module=c.size()>=2&&c[0]->kind==Kind::Id&&c[0]->text=="Hell"&&c[1]->text=="module";
    if(!is_module){if(m.name!="@main")err(m.root->loc,"imported file must be a module");m.entry=m.root;validate_names(m.root,{});return;}
    arity(c[1],0);
    for(size_t i=2;i<c.size();i++){
        E e=c[i];auto n=e->text;
        if(n=="run"){arity(e,1);if(i+1!=c.size()||m.name!="@main"||e->args[0]->kind!=Kind::Lambda||!e->args[0]->patterns.empty())err(e->loc,"invalid run");m.entry=e->args[0]->body;continue;}
        if(n=="export"){arity(e,1);m.exports.insert(literal_str(e->args[0]));continue;}
        if(n=="record"){
            arity(e,2);TypeSyntax t=TypeParser(literal_str(e->args[0])).run();RecordDecl r;r.module=m.name;r.name=t.name;
            if(!legal_id(t.name))err(e->loc,"invalid Record name");
            for(int j=0;j<=STR;j++)if(types[j].name==t.name)err(e->loc,"reserved type name");
            if(t.name=="Array"||t.name=="Cell"||t.name=="Tuple"||t.name=="Option"||t.name=="Result"||t.name=="Fn")err(e->loc,"reserved type name");
            std::set<std::string> used;
            for(auto& x:t.args){if(x.name.empty()||x.name[0]!='$'||!x.args.empty()||!used.insert(x.name).second)err(e->loc,"invalid Record type parameter");r.params.push_back(x.name);}
            used.clear();if(e->args[1]->kind!=Kind::Array)err(e->loc,"expected field list");
            for(auto& field:e->args[1]->args){auto a=literal_strings(field);if(a.size()!=2||!legal_id(a[0])||!used.insert(a[0]).second)err(field->loc,"invalid field");
                static const std::set<std::string> reserved={"let","copy","eq","ne","toString","print","stdout","while","with"};
                if(reserved.contains(a[0]))err(field->loc,"reserved field name");
                r.names.push_back(a[0]);r.types.push_back(a[1]);}
            if(m.records.contains(r.name)||m.funcs.contains(r.name))err(e->loc,"duplicate declaration");
            m.records.emplace(r.name,std::move(r));continue;
        }
        bool method=n=="method"||n=="recursiveMethod",fn=n=="function"||n=="recursiveFunction";
        if(!method&&!fn)err(e->loc,"unknown declaration: "+n);
        arity(e,method?5:4);size_t offset=method?1:0;FnDecl f;f.module=m.name;f.name=literal_str(e->args[offset]);if(!legal_id(f.name))err(e->loc,"invalid declaration name");f.params=literal_strings(e->args[offset+1]);f.result=literal_str(e->args[offset+2]);f.lambda=e->args[offset+3];f.recursive=n=="recursiveMethod"||n=="recursiveFunction";
        if(f.lambda->kind!=Kind::Lambda||f.lambda->patterns.size()!=f.params.size()+offset)err(e->loc,"function declaration arity");
        if(method){f.receiver=literal_str(e->args[0]);auto r=TypeParser(f.receiver).run();
            if(r.name.find('.')!=std::string::npos)err(e->loc,"external method prohibited");
            static const std::set<std::string> reserved={"let","copy","eq","ne","toString","print","stdout","while","with"};
            if(reserved.contains(f.name))err(e->loc,"reserved method name");
            std::string key=r.name+"."+f.name;if(m.methods.contains(key))err(e->loc,"duplicate method");m.methods.emplace(key,std::move(f));
        }else{if(m.funcs.contains(f.name)||m.records.contains(f.name))err(e->loc,"duplicate function");m.funcs.emplace(f.name,std::move(f));}
    }
    if(m.name=="@main"&&!m.entry)err(m.root->loc,"module missing run");
    for(auto& name:m.exports){if(auto i=m.funcs.find(name);i!=m.funcs.end())i->second.exported=true;else if(auto i=m.records.find(name);i!=m.records.end())i->second.exported=true;else err(m.root->loc,"unknown export "+name);}
    for(auto& [key,f]:m.methods){
        TypeSyntax r=TypeParser(f.receiver).run();auto j=m.records.find(r.name);if(j==m.records.end())err(f.lambda->loc,"method must target own Record");
        if(r.args.size()!=j->second.params.size())err(f.lambda->loc,"invalid generic receiver");
        std::set<std::string> v;for(auto& x:r.args)if(x.name.empty()||x.name[0]!='$'||!x.args.empty()||!v.insert(x.name).second)err(f.lambda->loc,"invalid generic receiver");
        if(std::find(j->second.names.begin(),j->second.names.end(),f.name)!=j->second.names.end())err(f.lambda->loc,"field/method collision");
    }
    // Imports in expressions and qualified type references participate in compilation.
    std::function<void(const E&)> scan=[&](const E& e){if(!e)return;
        if(e->kind==Kind::Call&&e->text=="import"&&e->receiver->kind==Kind::Id&&e->receiver->text=="Hell"){arity(e,1);load_module(literal_str(e->args[0]),e->loc);}
        scan(e->receiver);scan(e->body);for(auto& a:e->args)scan(a);
    };
    scan(m.root);
    validate_declarations(m);
    validate_names(m.root,{});
}
void Compiler::validate_names(const E& e,std::set<std::string> env){
    if(!e)return;
    if(e->kind==Kind::Id&&e->text!="Hell"&&!env.contains(e->text))err(e->loc,"unknown identifier "+e->text);
    if(e->kind==Kind::Lambda){
        std::function<void(const Pattern&)> insert=[&](const Pattern& p){if(p.list)for(auto& i:p.parts)insert(i);else if(p.name!="_")env.insert(p.name);};
        for(auto& p:e->patterns)insert(p);
        validate_names(e->body,std::move(env));return;
    }
    validate_names(e->receiver,env);for(auto& a:e->args)validate_names(a,env);
}
void Compiler::validate_declarations(Module& m){
    const std::map<std::string,size_t> builtin={{"Unit",0},{"Never",0},{"Int",0},{"UInt",0},{"Int128",0},{"Float",0},{"Bool",0},{"String",0},{"Array",1},{"Cell",1},{"Option",1},{"Result",2}};
    std::function<void(const TypeSyntax&,const std::set<std::string>&,bool,bool,const Loc&)> check;
    check=[&](const TypeSyntax& s,const std::set<std::string>& vars,bool pub,bool static_fn,const Loc& l){
        if(s.name.starts_with("$")){if(!vars.contains(s.name)||!s.args.empty())err(l,"unknown type variable "+s.name);return;}
        if(s.name=="Fn"){
            if(!static_fn||s.args.empty())err(l,"function type not allowed in stored values or results");
        }else if(auto i=builtin.find(s.name);i!=builtin.end()){if(s.args.size()!=i->second)err(l,"wrong type arity "+s.name);}
        else if(s.name!="Tuple"){
            auto& decl=record_decl(s.name,m.name,l);if(s.args.size()!=decl.params.size())err(l,"wrong Record type arity");
            if(pub&&!decl.exported)err(l,"public signature exposes private Record "+s.name);
        }
        for(auto& a:s.args)check(a,vars,pub,false,l);
    };
    std::function<void(const TypeSyntax&,std::set<std::string>&)> collect=[&](const TypeSyntax& s,std::set<std::string>& vars){if(s.name.starts_with("$"))vars.insert(s.name);for(auto& a:s.args)collect(a,vars);};
    for(auto& [n,r]:m.records){
        std::set<std::string> vars(r.params.begin(),r.params.end());for(auto& ty:r.types){auto t=TypeParser(ty).run();check(t,vars,r.exported,false,m.root->loc);if(t.name=="Never")err(m.root->loc,"Never cannot be stored");}
    }
    auto verify=[&](FnDecl& f,bool visible){
        std::set<std::string> vars;if(!f.receiver.empty())collect(TypeParser(f.receiver).run(),vars);
        for(auto& s:f.params)collect(TypeParser(s).run(),vars);
        for(auto& s:f.params){auto t=TypeParser(s).run();check(t,vars,visible,true,f.lambda->loc);if(t.name=="Never")err(f.lambda->loc,"Never cannot be a parameter");}
        check(TypeParser(f.result).run(),vars,visible,false,f.lambda->loc);
    };
    for(auto& [n,f]:m.funcs)verify(f,f.exported);
    for(auto& [n,f]:m.methods){auto r=TypeParser(f.receiver).run();verify(f,m.records.at(r.name).exported);}
    // Reject nominal type cycles even in uninstantiated generic declarations.
    std::set<std::string> active,visited;
    std::function<void(RecordDecl&)> walk;
    walk=[&](RecordDecl& r){
        auto name=qualified(r.module,r.name);if(visited.contains(name))return;
        if(!active.insert(name).second)err(m.root->loc,"cyclic Record definition");
        std::function<void(const TypeSyntax&)> scan_type=[&](const TypeSyntax& t){
            if(!t.name.starts_with("$")&&!builtin.contains(t.name)&&t.name!="Tuple"&&t.name!="Fn")
                walk(record_decl(t.name,r.module,m.root->loc));
            for(auto& a:t.args)scan_type(a);
        };
        for(auto& t:r.types)scan_type(TypeParser(t).run());
        active.erase(name);visited.insert(name);
    };
    for(auto& [n,r]:m.records)walk(r);
    // Resolve concrete Record definitions even if unused, so layout cycles are errors.
    for(auto& [n,r]:m.records)if(r.params.empty())resolve(TypeSyntax{n,{}},m.name,{},m.root->loc);
}
void Compiler::validate_concrete(Context& c){
    for(auto& [mod,m]:modules){
        auto check=[&](FnDecl& f){
            std::vector<TypeSyntax> params;if(!f.receiver.empty())params.push_back(TypeParser(f.receiver).run());
            for(auto& p:f.params)params.push_back(TypeParser(p).run());
            std::vector<Value> dummy;
            for(auto& s:params){
                if(s.name=="Fn"||!bound(s,{}))return;
                int t=resolve(s,f.module,{},f.lambda->loc);
                dummy.push_back(raw(t,"probe",dynamic(t)?std::set<int>{c.cur.id}:std::set<int>{},handle(t)?c.cur.id:-1));
            }
            if(!bound(TypeParser(f.result).run(),{}))return;
            std::string discard;Context probe=c;probe.out=&discard;call_named(probe,f,std::move(dummy),c.cur,f.lambda->loc);
        };
        for(auto& [n,f]:m.funcs)check(f);
        for(auto& [n,f]:m.methods)check(f);
    }
}
RecordDecl& Compiler::record_decl(const std::string& name,const std::string& module,const Loc& l){
    std::string mod=module,rn=name;auto pos=name.rfind('.');
    if(pos!=std::string::npos){mod=name.substr(0,pos);rn=name.substr(pos+1);if(mod!=module)load_module(mod,l);}
    auto& records=modules.at(mod).records;auto i=records.find(rn);if(i==records.end()||(mod!=module&&!i->second.exported))err(l,"unknown or private type "+name);return i->second;
}
int Compiler::resolve(const TypeSyntax& s,const std::string& mod,const std::map<std::string,int>& subs,const Loc& l){
    if(!s.name.empty()&&s.name[0]=='$'){auto i=subs.find(s.name);if(i==subs.end()||!s.args.empty())err(l,"unresolved type "+s.name);return i->second;}
    std::vector<int> a;for(auto& t:s.args)a.push_back(resolve(t,mod,subs,l));
    for(int i=0;i<=STR;i++)if(types[i].name==s.name){if(!a.empty())err(l,"primitive type arguments");return i;}
    auto count=[&](size_t n){if(a.size()!=n)err(l,"wrong number of type arguments: "+s.name);for(int t:a)if(t==NEVER)err(l,"Never cannot be stored");};
    if(s.name=="Array"){count(1);return array(a[0]);}if(s.name=="Cell"){count(1);return cell(a[0]);}if(s.name=="Option"){count(1);return option(a[0]);}if(s.name=="Result"){count(2);return result(a[0],a[1]);}if(s.name=="Tuple"){for(int t:a)if(t==NEVER)err(l,"Never cannot be stored");return tuple(a);}
    RecordDecl& r=record_decl(s.name,mod,l);count(r.params.size());
    std::string base=qualified(r.module,r.name);std::vector<std::string> names;for(int t:a)names.push_back(tn(t));std::string full=base+(a.empty()?"":"<"+cat(names)+">");
    for(size_t i=0;i<types.size();i++)if(types[i].k==RECORD&&types[i].name==full)return (int)i;
    if(!record_loading.insert(base).second)err(l,"cyclic Record definition");
    std::map<std::string,int> bind;for(size_t i=0;i<a.size();i++)bind[r.params[i]]=a[i];std::vector<int> fields;
    for(auto& ty:r.types){int t=resolve(TypeParser(ty).run(),r.module,bind,l);if(t==NEVER)err(l,"Never cannot be stored");fields.push_back(t);}
    record_loading.erase(base);int t=add_type(RECORD,full,fields,r.names);types[t].base=base;types[t].generic=a;return t;
}
void Compiler::match_type(const TypeSyntax& s,int actual,const std::string& mod,std::map<std::string,int>& sub,const Loc& l){
    if(s.name.starts_with("$")){auto [i,ok]=sub.emplace(s.name,actual);if(!ok&&i->second!=actual)err(l,"inconsistent type variable "+s.name);return;}
    Type t=types[actual];if(!s.args.empty()){
        auto aa=t.k==RECORD?t.generic:t.args;
        bool equal=t.k==RECORD?t.base==qualified(mod,s.name)||t.base==s.name:t.name==s.name;
        if(!equal||aa.size()!=s.args.size())err(l,"type mismatch: "+tn(actual));
        for(size_t i=0;i<aa.size();i++)match_type(s.args[i],aa[i],mod,sub,l);
    }else if(resolve(s,mod,sub,l)!=actual)err(l,"type mismatch: "+tn(actual));
}
void Compiler::bind(Context& c,const Pattern& p,Value v){
    if(!v.ns.empty()||v.type==NEVER)err(p.loc,"cannot bind namespace or Never");
    if(!p.list){if(p.name!="_")c.env[p.name]=std::move(v);return;}
    v=data(v,p.loc);auto t=types[v.type];if(t.k!=TUPLE&&t.k!=ARRAY)err(p.loc,"destructure requires Tuple or Array");
    if(t.k==TUPLE&&p.parts.size()>t.args.size())err(p.loc,"tuple pattern too long");
    if(t.k==ARRAY)emit(c,"if("+v.code+"->len < "+std::to_string(p.parts.size())+") fail(\"pattern out of range\");");
    for(size_t i=0;i<p.parts.size();i++){
        auto a=t.k==ARRAY?read_index(c,v,raw(INT,std::to_string(i)),p.loc):extract(c,t.args[i],v.code+".f"+std::to_string(i),v);bind(c,p.parts[i],a);
    }
}
Value Compiler::binding(Context& c,const E& e,Region d,int expected,bool root_form){
    if(e->args.empty())err(e->loc,"missing lambda");
    if(!root_form)arity(e,1);
    std::string block;Context b=c;b.out=&block;Region r=child(b);b.cur=r;
    std::vector<Value> values;
    if(!root_form){auto v=eval(b,e->receiver,r);if(v.type==NEVER||!v.ns.empty())err(e->loc,"cannot call let on Never or namespace");values.push_back(v);}
    Value fn=eval(b,e->args[0],r);if(!fn.fn)err(e->loc,"let expects static function");
    if(root_form){for(size_t i=1;i<e->args.size();i++)values.push_back(eval(b,e->args[i],r));}
    // Let receiver and explicit value arguments precede the lambda body.
    Value result=invoke(b,fn,std::move(values),d,e->loc,expected,!root_form);
    fits(b,result,d,e->loc);drop_region(b,r);
    if(result.type==NEVER){emit(c,"{\n"+block+"}");return result;}
    std::string name=id();emit(c,ct(result.type)+" "+name+";\n{\n"+block+name+"="+result.code+";\n}");
    return raw(result.type,name,result.roots,result.owner);
}
Value Compiler::invoke(Context& c,Value f,std::vector<Value> args,Region d,const Loc& l,int expected,bool spread){
    if(!f.fn)err(l,"expected lambda");
    auto cl=f.fn;
    if(cl->static_result>=0){if(args.size()!=cl->static_args.size())err(l,"callback argument count");for(size_t i=0;i<args.size();i++)type_is(args[i],cl->static_args[i],l);expected=cl->static_result;}
    if(cl->recursive){
        if(args.size()!=cl->rec_args.size())err(l,"recursive function arity");
        for(size_t i=0;i<args.size();i++)type_is(args[i],cl->rec_args[i],l);
        std::vector<std::string> caps;for(auto& [n,v]:cl->env)if((v.data()&&v.type!=NEVER)||v.fn){caps.push_back(n);args.push_back(v);}
        return call_special(c,"local:"+cl->key,cl->e,cl->module,cl->subs,std::move(args),cl->rec_result,true,d,l,cl->env,caps);
    }
    if(spread&&args.size()==1&&args[0].data()&&types[args[0].type].k==TUPLE&&cl->e->patterns.size()>1){
        Value a=args[0];args.clear();auto t=types[a.type];for(size_t i=0;i<t.args.size();i++)args.push_back(extract(c,t.args[i],a.code+".f"+std::to_string(i),a));
    }
    if(args.size()!=cl->e->patterns.size())err(l,"lambda argument count mismatch");
    std::string block;Context b=c;b.out=&block;b.env=cl->env;b.module=cl->module;b.subs=cl->subs;
    Region r=child(b);b.cur=r;
    for(size_t i=0;i<args.size();i++)bind(b,cl->e->patterns[i],args[i]);
    Value res=eval(b,cl->e->body,d,expected);fits(b,res,d,l);drop_region(b,r);
    if(res.type==NEVER){emit(c,"{\n"+block+"}");return res;}
    std::string name=id();emit(c,ct(res.type)+" "+name+";\n{\n"+block+name+"="+res.code+";\n}");
    return raw(res.type,name,res.roots,res.owner);
}
Value Compiler::call_named(Context& c,FnDecl& f,std::vector<Value> args,Region d,const Loc& l){
    std::vector<std::string> param=f.params;
    if(!f.receiver.empty())param.insert(param.begin(),f.receiver);
    if(args.size()!=param.size())err(l,"function argument count mismatch");
    std::map<std::string,int> subs;std::vector<TypeSyntax> signatures;
    for(const auto& p:param)signatures.push_back(TypeParser(p).run());
    for(size_t i=0;i<args.size();i++){
        if(signatures[i].name=="Fn"){if(!args[i].fn)err(l,"function argument requires a static lambda");}
        else{if(!args[i].data())err(l,"expected runtime argument");match_type(signatures[i],args[i].type,f.module,subs,l);}
    }
    for(size_t i=0;i<args.size();i++)if(signatures[i].name=="Fn"){
        auto& sg=signatures[i];std::vector<int> argtypes;std::vector<Value> dummy;
        for(size_t j=0;j+1<sg.args.size();j++){
            if(!bound(sg.args[j],subs))err(l,"callback argument type is not determined");
            int t=resolve(sg.args[j],f.module,subs,l);argtypes.push_back(t);dummy.push_back(raw(t,"probe",dynamic(t)?std::set<int>{c.cur.id}:std::set<int>{},handle(t)?c.cur.id:-1));
        }
        int want=bound(sg.args.back(),subs)?resolve(sg.args.back(),f.module,subs,l):-1;
        std::string discard;Context probe=c;probe.out=&discard;
        Value v=invoke(probe,args[i],dummy,c.cur,l,want);
        if(v.type==NEVER&&want<0)err(l,"cannot infer callback result from Never");
        if(v.type!=NEVER)match_type(sg.args.back(),v.type,f.module,subs,l);
        auto typed=std::make_shared<Closure>(*args[i].fn);typed->static_args=std::move(argtypes);typed->static_result=resolve(sg.args.back(),f.module,subs,l);args[i].fn=typed;
    }
    int ret=resolve(TypeParser(f.result).run(),f.module,subs,l);
    std::function<std::string(const Value&)> shape=[&](const Value& v){
        if(v.data())return std::to_string(v.type);
        if(!v.fn)err(l,"static namespace argument");
        std::string s="F"+v.fn->key+"<";
        for(int t:v.fn->static_args)s+=std::to_string(t)+",";
        s+=std::to_string(v.fn->static_result)+">";
        for(auto& [n,x]:v.fn->env)if(x.data()||x.fn)s+=":"+n+"="+shape(x);
        return s;
    };
    std::string key=f.module+":"+f.receiver+":"+f.name+"#";
    for(auto& v:args)key+=":"+shape(v);
    return call_special(c,key,f.lambda,f.module,std::move(subs),std::move(args),ret,f.recursive,d,l);
}
Value Compiler::call_special(Context& c,const std::string& key,E expression,std::string module,std::map<std::string,int> subs,std::vector<Value> args,int ret,bool rec,Region d,const Loc& l,Env capture,std::vector<std::string> capture_names){
    // Static functions specialize a call; only their captured runtime values enter the ABI.
    std::vector<Value> flat,shape;
    std::function<Value(Value)> pack=[&](Value v)->Value{
        if(v.data()){size_t i=flat.size();flat.push_back(v);v.code="#"+std::to_string(i);return v;}
        if(v.fn){auto fn=std::make_shared<Closure>(*v.fn);for(auto& [n,x]:fn->env)if(x.data()||x.fn)x=pack(x);v.fn=fn;return v;}
        err(l,"namespace cannot be passed as argument");
    };
    for(auto& v:args)shape.push_back(pack(v));
    args=std::move(flat);
    auto it=specials.find(key);
    if(it==specials.end()){
        std::string identity=key.substr(0,key.find('#'));
        for(const auto& a:active_calls)if(a!=key&&a.substr(0,a.find('#'))==identity)err(l,"recursive specialization changes concrete type");
        Special s;s.name=id("fn");s.result=ret;s.dst=root();s.cur=root();s.recursive=rec;s.active=true;relation(s.dst,s.cur);
        std::string params="Region* dst, Region* cur";
        for(size_t i=0;i<args.size();i++){
            auto a=data(args[i],l);s.types.push_back(a.type);int r=dynamic(a.type)?root():-1;s.roots.push_back(r);if(r>=0)relation(r,s.cur);
            params+=", "+ct(a.type)+" p"+std::to_string(i);
        }
        s.proto="static "+ct(ret)+" "+s.name+"("+params+")";
        if(dynamic(ret))s.result_roots.insert(s.dst);
        it=specials.emplace(key,std::move(s)).first;
        Special& sp=it->second;active_calls.push_back(key);
        std::string code;Context b{&code,{},Region{sp.cur,"cur"},module,std::move(subs),std::make_shared<Check>()};
        b.check->recursive=rec;b.check->dst=sp.dst;b.check->formal={sp.dst,sp.cur};
        for(int r:sp.roots)if(r>=0)b.check->formal.insert(r);
        Region frame=child(b);b.cur=frame;
        std::vector<Value> params_v;
        for(size_t i=0;i<args.size();i++){int r=sp.roots[i],t=sp.types[i];params_v.push_back(raw(t,"p"+std::to_string(i),r<0?std::set<int>{}:std::set<int>{r},handle(t)?r:-1));}
        std::function<Value(Value)> unpack=[&](Value v)->Value{
            if(v.data())return params_v.at(std::stoul(v.code.substr(1)));
            if(v.fn){auto fn=std::make_shared<Closure>(*v.fn);for(auto& [n,x]:fn->env)if(x.data()||x.fn)x=unpack(x);v.fn=fn;}return v;
        };
        std::vector<Value> logical;for(auto& v:shape)logical.push_back(unpack(v));
        bool local=key.starts_with("local:");
        size_t nargs=logical.size()-capture_names.size();
        if(local){
            b.env=std::move(capture);for(size_t i=0;i<capture_names.size();i++)b.env[capture_names[i]]=logical[nargs+i];
            Value self=closure(b,expression);self.fn->key=key.substr(6);self.fn->recursive=true;self.fn->rec_result=ret;for(size_t i=0;i<nargs;i++)self.fn->rec_args.push_back(logical[i].type);
            if(expression->patterns.size()!=nargs+1)err(l,"recursive lambda signature mismatch");
            bind(b,expression->patterns[0],self);
            for(size_t i=0;i<nargs;i++)bind(b,expression->patterns[i+1],logical[i]);
        }else{
            if(expression->patterns.size()!=nargs)err(l,"function signature mismatch");
            for(size_t i=0;i<nargs;i++)bind(b,expression->patterns[i],logical[i]);
        }
        Value v=eval(b,expression->body,{sp.dst,"dst"},ret);type_is(v,ret,l);fits(b,v,{sp.dst,"dst"},l);
        if(rec)for(int r:v.roots)if(r!=0&&r!=sp.dst)err(l,"recursive function cannot return existing region-dependent value; use copy()");
        sp.result_roots=v.roots;sp.result_owner=v.owner;sp.constraints=b.check->constraints;
        drop_region(b,frame);if(v.type!=NEVER)emit(b,"return "+v.code+";");else emit(b,"return ("+ct(ret)+"){0};");
        sp.body=sp.proto+" {\n"+code+"}\n";sp.active=false;active_calls.pop_back();
    }else if(it->second.active){
        if(!rec)err(l,"recursive call requires recursive declaration");
        auto a=std::find(active_calls.begin(),active_calls.end(),key);
        for(;a!=active_calls.end();++a)if(!specials.at(*a).recursive)err(l,"mutual recursion requires recursive declarations");
    }
    auto& sp=it->second;
    if(sp.types.size()!=args.size())err(l,"specialization argument mismatch");
    std::map<int,std::set<int>> map{{0,{0}},{sp.dst,{d.id}},{sp.cur,{c.cur.id}}};
    std::vector<std::string> vals{d.ptr,c.cur.ptr};
    for(size_t i=0;i<args.size();i++){
        type_is(args[i],sp.types[i],l);
        if(sp.roots[i]>=0){
            fits(c,args[i],c.cur,l);
            if(handle(args[i].type)){auto r=owner(c,args[i]);map[sp.roots[i]]={r.id};}
            else map[sp.roots[i]]=args[i].roots;
        }
        vals.push_back(args[i].code);
    }
    for(auto [a,b]:sp.constraints)for(int x:map[a])for(int y:map[b])require(c,x,y,l);
    std::set<int> roots;for(int r:sp.result_roots){if(!map.contains(r))err(l,"unresolved returned region");roots=merge(roots,map[r]);}
    int own=-1;if(map.contains(sp.result_owner)&&map[sp.result_owner].size()==1)own=*map[sp.result_owner].begin();
    if(ret==NEVER){emit(c,sp.name+"("+cat(vals)+");");return raw(NEVER,"");}
    Value out=temp(c,ret,sp.name+"("+cat(vals)+")",roots,own);fits(c,out,d,l);return out;
}
Value Compiler::eval(Context& c,const E& e,Region d,int expected){
    Value v;
    switch(e->kind){
        case Kind::Id:if(e->text=="Hell")return ns("Hell");if(auto it=c.env.find(e->text);it!=c.env.end())v=it->second;else err(e->loc,"unknown identifier "+e->text);break;
        case Kind::Integer:v=integer(c,e,expected);break;
        case Kind::Float:v=raw(FLOAT,"("+e->text+")");break;
        case Kind::String:v=raw(STR,sl(e->text),{0});break;
        case Kind::Boolean:v=raw(BOOL,e->text);break;
        case Kind::Lambda:return closure(c,e);
        case Kind::Array:{
            int elem=-1;if(expected>=0&&types[expected].k==ARRAY)elem=types[expected].args[0];
            std::vector<Value> values;
            for(auto& x:e->args){auto a=eval(c,x,d,elem);if(a.type==NEVER&&elem>=0)a=raw(elem,"("+ct(elem)+"){0}");a=data(a,x->loc);if(elem<0)elem=a.type;type_is(a,elem,x->loc);values.push_back(a);}
            if(elem<0)err(e->loc,"empty array requires element type");
            v=new_array(c,elem,d,std::to_string(values.size()));for(auto& a:values)push(c,v,a,e->loc);break;
        }
        case Kind::Call:v=call(c,e,d,expected);break;
    }
    if(expected>=0&&v.data())type_is(v,expected,e->loc);
    if(v.data())fits(c,v,d,e->loc);
    return v;
}
Value Compiler::conditional(Context& c,Value cond,Value yes,Value no,Region d,const Loc& l,int expected){
    type_is(cond,BOOL,l);std::string a,b;Context ca=c;ca.out=&a;Context cb=c;cb.out=&b;
    Value x=invoke(ca,yes,{},d,l,expected),y=invoke(cb,no,{},d,l,x.type==NEVER?expected:x.type);
    int t=unify(x.type,y.type,l);if(t==NEVER){emit(c,"if("+cond.code+"){\n"+a+"}else{\n"+b+"}");return raw(NEVER,"");}
    std::string n=id();emit(c,ct(t)+" "+n+";\nif("+cond.code+"){\n"+a+(x.type==NEVER?"":n+"="+x.code+";")+"\n}else{\n"+b+(y.type==NEVER?"":n+"="+y.code+";")+"\n}");
    return raw(t,n,merge(x.roots,y.roots),x.owner==y.owner?x.owner:-1);
}
Value Compiler::call(Context& c,const E& e,Region d,int expected){
    if(e->text=="let"){
        bool hell=e->receiver->kind==Kind::Id&&e->receiver->text=="Hell";
        return binding(c,e,d,expected,hell);
    }
    bool forward=e->text=="while"||e->text=="set"||e->text=="push"||e->text=="clear"||e->text=="reserve"||e->text=="swap"||e->text=="unwrap"||e->text=="unwrapErr"||e->text=="unwrapOr"||e->text=="with";
    // A Record may use an Array/Option method name; its ordinary receiver
    // must not get destination propagation. Probe only when such a collision
    // is actually declared and the placement difference matters.
    if(forward&&d.id!=c.cur.id&&e->text!="while"&&e->text!="with"){
        bool possible=false;
        for(auto& [mod,m]:modules)for(auto& [name,r]:m.records)
            if(m.methods.contains(name+"."+e->text)||std::find(r.names.begin(),r.names.end(),e->text)!=r.names.end())possible=true;
        if(possible){Compiler probe=*this;std::string discarded;Context pc=c;pc.out=&discarded;
            if(c.check)pc.check=std::make_shared<Check>(*c.check);
            auto rv=probe.eval(pc,e->receiver,pc.cur);
            if(rv.data()&&probe.types[rv.type].k==RECORD)forward=false;
        }
    }
    auto v=eval(c,e->receiver,forward?d:c.cur);
    if(!v.ns.empty())return rootcall(c,e,d,expected,v.ns);
    if(v.type==NEVER)err(e->loc,"method on Never");
    return method(c,e,std::move(v),d,expected);
}
Value Compiler::rootcall(Context& c,const E& e,Region d,int expected,const std::string& space){
    std::string n=e->text;
    if(space=="math")return math(c,e,d);
    if(space=="collections")return collection(c,e,d);
    if(space!="Hell"){
        auto& m=modules.at(space);
        auto i=m.funcs.find(n);if(i==m.funcs.end()||(space!=c.module&&!i->second.exported))err(e->loc,"unknown or private function "+n);
        std::vector<Value> args;std::map<std::string,int> sub;
        if(e->args.size()!=i->second.params.size())err(e->loc,"function argument count mismatch");
        for(size_t k=0;k<e->args.size();k++){
            auto syntax=TypeParser(i->second.params[k]).run();int want=-1;
            if(syntax.name!="Fn"&&bound(syntax,sub))want=resolve(syntax,space,sub,e->loc);
            auto v=getarg(c,e,k,c.cur,want);if(v.data())match_type(syntax,v.type,space,sub,e->loc);args.push_back(v);
        }
        return call_named(c,i->second,std::move(args),d,e->loc);
    }
    if(n=="value"){arity(e,1);return eval(c,e->args[0],d,expected);}
    if(n=="unit"){arity(e,0);return unit();}
    if(n=="stdin"){arity(e,0);return temp(c,STR,"read_stdin("+d.ptr+")",{d.id});}
    if(n=="panic"){arity(e,1);auto x=getarg(c,e,0,c.cur,STR);emit(c,"panic_s("+x.code+");");return raw(NEVER,"");}
    if(n=="import"){arity(e,1);auto name=literal_str(e->args[0]);load_module(name,e->loc);return ns(name);}
    if(n=="local"){arity(e,0);return ns(c.module);}
    if(n=="values"){
        std::vector<Value> a;std::vector<int> t;
        for(size_t i=0;i<e->args.size();i++){int want=expected>=0&&types[expected].k==TUPLE&&i<types[expected].args.size()?types[expected].args[i]:-1;auto v=data(getarg(c,e,i,d,want),e->loc);a.push_back(v);t.push_back(v.type);}
        return construct(c,tuple(t),a,d,e->loc);
    }
    if(n=="array"){arity(e,2);auto size=getarg(c,e,0,c.cur,INT);auto init=data(getarg(c,e,1,d,expected>=0&&types[expected].k==ARRAY?types[expected].args[0]:-1),e->loc);
        auto a=new_array(c,init.type,d,size.code);std::string i=id("i");emit(c,"for(I "+i+"=0;"+i+"<"+size.code+";++"+i+") {");push(c,a,init,e->loc);emit(c,"}");return a;
    }
    if(n=="empty"){arity(e,1);int t=parse_type(literal_str(e->args[0]),c,e->loc);if(t==NEVER)err(e->loc,"Never cannot be stored");return new_array(c,t,d);}
    if(n=="range"){arity(e,2);auto a=getarg(c,e,0,c.cur,INT),b=getarg(c,e,1,c.cur,INT);return temp(c,array(INT),"range_array("+d.ptr+","+a.code+","+b.code+",false)",{d.id},d.id);}
    if(n=="cell"){arity(e,1);auto v=data(getarg(c,e,0,d,expected>=0&&types[expected].k==CELL?types[expected].args[0]:-1),e->loc);fits(c,v,d,e->loc);auto x=temp(c,v.type,v.code,v.roots,v.owner);return temp(c,cell(v.type),"cell_new("+d.ptr+",sizeof("+ct(v.type)+"), &"+x.code+")",{d.id},d.id);}
    if(n=="some"){arity(e,1);auto v=data(getarg(c,e,0,d,expected>=0&&types[expected].k==OPTION?types[expected].args[0]:-1),e->loc);return result_case(c,option(v.type),true,v,d,e->loc);}
    if(n=="none"){arity(e,1);return result_case(c,option(parse_type(literal_str(e->args[0]),c,e->loc)),false,{},d,e->loc);}
    if(n=="ok"||n=="err"){arity(e,2);int other=parse_type(literal_str(e->args[0]),c,e->loc);auto v=data(getarg(c,e,1,d,expected>=0&&types[expected].k==RESULT?types[expected].args[n=="ok"?0:1]:-1),e->loc);return result_case(c,n=="ok"?result(v.type,other):result(other,v.type),n=="ok",v,d,e->loc);}
    if(n=="new"){if(e->args.empty())err(e->loc,"missing Record type");int t=parse_type(literal_str(e->args[0]),c,e->loc);Type type=types[t];if(type.k!=RECORD||type.args.size()+1!=e->args.size())err(e->loc,"Record field count");std::vector<Value> a;for(size_t i=0;i<type.args.size();i++)a.push_back(data(getarg(c,e,i+1,d,type.args[i]),e->loc));return construct(c,t,a,d,e->loc);}
    if(n=="while")return loop(c,e,unit(),d,false);
    if(n=="generate"){
        arity(e,2);Value count=getarg(c,e,0,c.cur,INT),fn=getarg(c,e,1,c.cur);std::string body,i=id("i");Context b=c;b.out=&body;Region r=child(b);b.cur=r;
        int want=expected>=0&&types[expected].k==ARRAY?types[expected].args[0]:-1;
        auto v=invoke(b,fn,{raw(INT,i)},d,e->loc,want);
        if(v.type==NEVER){if(want<0)err(e->loc,"generate needs result type");v=raw(want,"("+ct(want)+"){0}");}
        auto a=new_array(c,v.type,d,count.code);push(b,a,v,e->loc);drop_region(b,r);
        emit(c,"for(I "+i+"=0;"+i+"<"+count.code+";++"+i+"){\n"+body+"}");return a;
    }
    err(e->loc,"unknown Hell method "+n);
}
Value Compiler::method(Context& c,const E& e,Value v,Region d,int expected){
    std::string n=e->text;
    if(v.fn){
        if(n=="recursive"){
            arity(e,2);if(v.fn->recursive)err(e->loc,"already recursive");
            auto f=std::make_shared<Closure>(*v.fn);f->recursive=true;for(auto& name:literal_strings(e->args[0]))f->rec_args.push_back(parse_type(name,c,e->loc));f->rec_result=parse_type(literal_str(e->args[1]),c,e->loc);
            if(f->e->patterns.size()!=f->rec_args.size()+1)err(e->loc,"recursive signature mismatch");
            v.fn=f;
            std::vector<Value> dummy;for(int t:f->rec_args)dummy.push_back(raw(t,"probe",dynamic(t)?std::set<int>{c.cur.id}:std::set<int>{},handle(t)?c.cur.id:-1));
            std::string discard;Context probe=c;probe.out=&discard;invoke(probe,v,dummy,c.cur,e->loc,f->rec_result);
            return v;
        }
        if(n=="call"){
            std::vector<Value> a;
            if(v.fn->recursive&&v.fn->rec_args.size()!=e->args.size())err(e->loc,"recursive argument count");
            for(size_t i=0;i<e->args.size();i++)a.push_back(eval(c,e->args[i],c.cur,v.fn->recursive?v.fn->rec_args[i]:-1));
            return invoke(c,v,std::move(a),d,e->loc,expected);
        }
        err(e->loc,"unknown function method "+n);
    }
    v=data(v,e->loc);
    if(n=="copy"){arity(e,0);return temp(c,v.type,"copy_"+std::to_string(v.type)+"("+d.ptr+","+v.code+")",dynamic(v.type)?std::set<int>{d.id}:std::set<int>{},handle(v.type)?d.id:-1);}
    if(n=="eq"||n=="ne"){arity(e,1);auto a=getarg(c,e,0,c.cur,v.type);return temp(c,BOOL,(n=="ne"?"!":"")+std::string("eq_")+std::to_string(v.type)+"("+v.code+","+a.code+")");}
    if(n=="toString"||n=="print"||n=="stdout"){
        arity(e,0);if(n=="toString"){
            if(v.type==STR)return v;
            return temp(c,STR,"format_"+std::to_string(v.type)+"("+d.ptr+","+v.code+")",{d.id});
        }
        if(v.type==STR)emit(c,"write_s("+v.code+"); newline();");
        else {std::string r=id("print");emit(c,"{ Region "+r+"={0}; write_s(format_"+std::to_string(v.type)+"(&"+r+","+v.code+")); newline(); drop(&"+r+"); }");}
        return unit();
    }
    if(n=="while")return loop(c,e,v,d,true);
    if(n=="parse"&&v.type==STR)return string_method(c,e,v,d);
    if(numeric(v.type))return numeric_method(c,e,v,d);
    if(v.type==BOOL){
        if(n=="not"){arity(e,0);return temp(c,BOOL,"!"+v.code);}
        if(n=="and"||n=="or"||n=="xor"){arity(e,1);auto a=getarg(c,e,0,c.cur,BOOL);return temp(c,BOOL,"("+v.code+(n=="and"?" & ":n=="or"?" | ":" ^ ")+a.code+")");}
        if(n=="ifElse"){arity(e,2);auto a=getarg(c,e,0,c.cur),b=getarg(c,e,1,c.cur);return conditional(c,v,a,b,d,e->loc,expected);}
        if(n=="select"){arity(e,2);auto a=getarg(c,e,0,d,expected),b=getarg(c,e,1,d,a.type);fits(c,a,d,e->loc);fits(c,b,d,e->loc);return temp(c,a.type,"("+v.code+"?"+a.code+":"+b.code+")",merge(a.roots,b.roots),a.owner==b.owner?a.owner:-1);}
        if(n=="then"||n=="andThen"||n=="orElse"){arity(e,1);auto f=getarg(c,e,0,c.cur);std::string code;Context b=c;b.out=&code;Value a=invoke(b,f,{},c.cur,e->loc,n=="then"?-1:BOOL);
            if(n=="then"){emit(c,"if("+v.code+"){\n"+code+"}");return unit();}
            std::string r=id();emit(c,"bool "+r+"="+v.code+"; if("+std::string(n=="orElse"?"!":"")+v.code+"){\n"+code+(a.type==NEVER?"":r+"="+a.code+";")+"}");return raw(BOOL,r);}
    }
    K k=types[v.type].k;
    if(k==STR)return string_method(c,e,v,d);
    if(k==ARRAY)return array_method(c,e,v,d,expected);
    if(k==CELL){
        if(n=="get"){arity(e,0);int t=types[v.type].args[0];std::string name=id();emit(c,ct(t)+" "+name+"; memcpy(&"+name+","+v.code+"->data,sizeof("+name+"));");return raw(t,name,dynamic(t)?v.roots:std::set<int>{});}
        if(n=="set"){arity(e,1);Region r=owner(c,v);auto a=getarg(c,e,0,r,types[v.type].args[0]);fits(c,a,r,e->loc);auto x=temp(c,a.type,a.code,a.roots,a.owner);emit(c,"memcpy("+v.code+"->data,&"+x.code+",sizeof("+x.code+"));");return v;}
    }
    if(k==OPTION||k==RESULT)return union_method(c,e,v,d,expected);
    if(k==TUPLE){
        if(n=="len"){arity(e,0);return raw(INT,std::to_string(types[v.type].args.size()));}
        if(n=="at"){arity(e,1);size_t i=literal_index(e->args[0]);if(i>=types[v.type].args.size())err(e->loc,"tuple index out of range");return extract(c,types[v.type].args[i],v.code+".f"+std::to_string(i),v);}
    }
    if(k==RECORD){
        Type t=types[v.type];auto j=std::find(t.fields.begin(),t.fields.end(),n);
        if(j!=t.fields.end()){arity(e,0);size_t i=j-t.fields.begin();return extract(c,t.args[i],v.code+".f"+std::to_string(i),v);}
        if(n=="with"){arity(e,2);auto f=literal_str(e->args[0]);auto j=std::find(t.fields.begin(),t.fields.end(),f);if(j==t.fields.end())err(e->loc,"unknown field");
            size_t k=j-t.fields.begin();std::vector<Value> a;for(size_t i=0;i<t.args.size();i++)a.push_back(i==k?getarg(c,e,1,d,t.args[i]):extract(c,t.args[i],v.code+".f"+std::to_string(i),v));return construct(c,v.type,a,d,e->loc);}
        std::string mod="@main",base=t.base;size_t p=base.rfind('.');if(p!=std::string::npos){mod=base.substr(0,p);base=base.substr(p+1);}
        auto& m=modules.at(mod);auto it=m.methods.find(base+"."+n);if(it!=m.methods.end()){
            auto& f=it->second;if(e->args.size()!=f.params.size())err(e->loc,"method argument count");
            std::map<std::string,int> sub;match_type(TypeParser(f.receiver).run(),v.type,mod,sub,e->loc);
            std::vector<Value> a{v};
            for(size_t i=0;i<e->args.size();i++){auto ty=TypeParser(f.params[i]).run();int want=-1;if(ty.name!="Fn"&&bound(ty,sub))want=resolve(ty,mod,sub,e->loc);auto arg=getarg(c,e,i,c.cur,want);if(arg.data())match_type(ty,arg.type,mod,sub,e->loc);a.push_back(arg);}
            return call_named(c,f,std::move(a),d,e->loc);
        }
    }
    err(e->loc,"unknown method "+tn(v.type)+"."+n);
}
Value Compiler::numeric_method(Context& c,const E& e,Value v,Region d){
    std::string n=e->text;int t=v.type;std::string a=v.code;
    if(n=="as"){arity(e,1);int to=parse_type(literal_str(e->args[0]),c,e->loc);if(!numeric(to))err(e->loc,"numeric conversion required");if(t==to)return v;std::string s;
        if(to==FLOAT)s="(F)("+a+")";
        else if(t==FLOAT)s=std::string(to==INT?"f_to_i":to==UINT?"f_to_u":"f_to_x")+"("+a+")";
        else if(to==WIDE)s="(X)("+a+")";
        else s=std::string(to==INT?"x_to_i":"x_to_u")+"((X)"+a+")";
        return temp(c,to,s);
    }
    if(n=="to"&&t==INT){arity(e,1);auto b=getarg(c,e,0,c.cur,INT);return temp(c,array(INT),"range_array("+d.ptr+","+a+","+b.code+",true)",{d.id},d.id);}
    std::string wrap=t==INT?"i_from":t==WIDE?"x_from":"",ut=t==WIDE?"UX":"U";
    auto bits=[&](std::string s){return "("+ut+")("+s+")";};
    auto finish=[&](std::string s){return wrap.empty()?s:wrap+"("+s+")";};
    if(n=="neg"||n=="abs"||n=="bitNot"){
        arity(e,0);if(n=="bitNot"){if(!integral(t))err(e->loc,"integer required");return temp(c,t,finish("~"+bits(a)));}
        if(t==UINT)err(e->loc,"signed number required");
        if(n=="neg")return temp(c,t,t==FLOAT?"-"+a:finish("("+ut+")0-"+bits(a)));
        return temp(c,t,std::string(t==FLOAT?"fabs":t==INT?"i_abs":"x_abs")+"("+a+")");
    }
    if(n=="shl"||n=="shr"){
        if(!integral(t))err(e->loc,"integer required");
        arity(e,1);auto b=getarg(c,e,0,c.cur,INT);std::string w=t==WIDE?"128":"64";std::string s;
        if(n=="shr"&&t!=UINT)s=std::string(t==INT?"i_shr":"x_shr")+"("+a+","+b.code+")";else s=finish(bits(a)+(n=="shl"?"<<":">>")+"shift("+b.code+","+w+")");
        return temp(c,t,s);
    }
    if(n=="add"||n=="sub"||n=="mul"||n=="div"||n=="mod"||n=="lt"||n=="le"||n=="gt"||n=="ge"||n=="min"||n=="max"||n=="bitAnd"||n=="bitOr"||n=="bitXor"){
        arity(e,1);auto b=getarg(c,e,0,c.cur,t);std::string z=b.code,op;
        if(n=="lt"||n=="le"||n=="gt"||n=="ge"){op=n=="lt"?"<":n=="le"?"<=":n=="gt"?">":">=";return temp(c,BOOL,a+op+z);}
        if(n=="min"||n=="max")return temp(c,t,t==FLOAT?std::string(n=="min"?"f_min":"f_max")+"("+a+","+z+")":"("+a+(n=="min"?"<":">")+z+"?"+a+":"+z+")");
        if(n=="div"||n=="mod"){if(t==FLOAT){if(n=="mod")err(e->loc,"integer remainder requires integer");return temp(c,t,a+"/"+z);}
            return temp(c,t,std::string(t==INT?"i_":t==UINT?"u_":"x_")+n+"("+a+","+z+")");}
        op=n=="add"?"+":n=="sub"?"-":n=="mul"?"*":n=="bitAnd"?"&":n=="bitOr"?"|":"^";
        if(t==FLOAT){if(n.starts_with("bit"))err(e->loc,"integer bit operation required");return temp(c,t,a+op+z);}
        return temp(c,t,finish(bits(a)+op+bits(z)));
    }
    err(e->loc,"unknown numeric method "+n);
}
Value Compiler::loop(Context& c,const E& e,Value v,Region d,bool state){
    arity(e,2);auto test=getarg(c,e,0,c.cur),body=getarg(c,e,1,c.cur);Value acc=state?temp(c,v.type,v.code,v.roots,v.owner):unit();
    if(state){fits(c,acc,d,e->loc);if(dynamic(acc.type)){acc.roots={d.id};acc.owner=-1;}}
    std::string code;Context b=c;b.out=&code;Region r=child(b);b.cur=r;
    auto passed=state?std::vector<Value>{acc}:std::vector<Value>{};
    auto t=invoke(b,test,passed,r,e->loc,BOOL);type_is(t,BOOL,e->loc);
    if(t.type!=NEVER)emit(b,"if(!"+t.code+") { drop("+r.ptr+"); break; }");
    auto x=invoke(b,body,passed,state?d:r,e->loc,state?acc.type:-1);
    if(state){fits(b,x,d,e->loc);if(x.type!=NEVER)emit(b,acc.code+"="+x.code+";");acc.roots=merge(acc.roots,x.roots);if(x.owner!=acc.owner)acc.owner=-1;}
    drop_region(b,r);emit(c,"for(;;){\n"+code+"}");return acc;
}
Value Compiler::string_method(Context& c,const E& e,Value v,Region d){
    auto n=e->text;std::string a=v.code;
    if(n=="len"){arity(e,0);return temp(c,INT,a+".n");}
    if(n=="at"){arity(e,1);auto i=getarg(c,e,0,c.cur,INT);emit(c,"index_check("+i.code+","+a+".n);");return temp(c,INT,"(I)"+a+".p["+i.code+"]");}
    if(n=="slice"){arity(e,2);auto l=getarg(c,e,0,c.cur,INT),h=getarg(c,e,1,c.cur,INT);return temp(c,STR,"str_slice("+d.ptr+","+a+","+l.code+","+h.code+")",{d.id});}
    if(n=="concat"){arity(e,1);auto b=getarg(c,e,0,c.cur,STR);return temp(c,STR,"concat("+d.ptr+","+a+","+b.code+")",{d.id});}
    if(n=="split"){arity(e,1);auto b=getarg(c,e,0,c.cur,STR);return temp(c,array(STR),"split_string("+d.ptr+","+a+","+b.code+")",{d.id},d.id);}
    if(n=="tokens"||n=="ints"){arity(e,0);return temp(c,array(n=="tokens"?STR:INT),"tokens("+d.ptr+","+a+","+(n=="tokens"?"false":"true")+")",{d.id},d.id);}
    if(n=="int"){arity(e,0);return temp(c,INT,"ints_value("+a+")");}
    if(n=="parse"){
        arity(e,1);int t=parse_type(literal_str(e->args[0]),c,e->loc);if(!numeric(t))err(e->loc,"parse requires numeric type");
        int o=option(t);std::string x=id();emit(c,ct(o)+" "+x+"={0};");
        if(t==FLOAT)emit(c,x+".tag=parse_float("+c.cur.ptr+","+a+",&"+x+".f0);");
        else{
            std::string u=id();emit(c,"UX "+u+"=0;");
            std::string max=t==INT?"(UX)INT64_MAX":t==UINT?"(UX)UINT64_MAX":"(((UX)1<<127)-1)";
            emit(c,x+".tag=parse_integer("+a+","+max+",("+max+")+1,"+(t==UINT?"true":"false")+",&"+u+");");
            emit(c,"if("+x+".tag) "+x+".f0="+(t==INT?"i_from((U)"+u+")":t==WIDE?"x_from("+u+")":"(U)"+u)+";");
        }return raw(o,x);
    }
    if(n=="bytes"){arity(e,0);auto b=new_array(c,INT,d,a+".n");std::string i=id("i");emit(c,"for(I "+i+"=0;"+i+"<"+a+".n;++"+i+"){");auto x=temp(c,INT,"(I)"+a+".p["+i+"]");push(c,b,x,e->loc);emit(c,"}");return b;}
    if(n=="write"){arity(e,0);emit(c,"write_s("+a+");");return unit();}
    if(n=="lt"||n=="le"||n=="gt"||n=="ge"){arity(e,1);auto b=getarg(c,e,0,c.cur,STR);return temp(c,BOOL,"str_cmp("+a+","+b.code+")"+(n=="lt"?"<":n=="le"?"<=":n=="gt"?">":">=")+"0");}
    err(e->loc,"unknown String method "+n);
}
Value Compiler::array_method(Context& c,const E& e,Value v,Region d,int expected){
    std::string n=e->text,a=v.code;int elem=types[v.type].args[0];Region own=owner(c,v);
    if(n=="len"||n=="capacity"||n=="isEmpty"){arity(e,0);return temp(c,n=="isEmpty"?BOOL:INT,a+(n=="len"?"->len":n=="capacity"?"->cap":"->len==0"));}
    if(n=="at"){arity(e,1);return read_index(c,v,getarg(c,e,0,c.cur,INT),e->loc);}
    if(n=="get"||n=="pop"){
        arity(e,n=="get"?1:0);int t=option(elem);std::string out=id();emit(c,ct(t)+" "+out+"={0};");
        if(n=="get"){auto i=getarg(c,e,0,c.cur,INT);emit(c,"if("+i.code+"<0) fail(\"negative index\"); if("+i.code+"<"+a+"->len){"+out+".tag=true; array_get("+a+","+i.code+",&"+out+".f0);}");}
        else emit(c,"iter_check("+a+"); if("+a+"->len){"+out+".tag=true; array_get("+a+","+a+"->len-1,&"+out+".f0); --"+a+"->len;}");
        return raw(t,out,dynamic(t)?v.roots:std::set<int>{});
    }
    if(n=="push"){arity(e,1);push(c,v,getarg(c,e,0,own,elem),e->loc);return v;}
    if(n=="set"){arity(e,2);auto i=getarg(c,e,0,c.cur,INT);auto x=getarg(c,e,1,own,elem);fits(c,x,own,e->loc);auto val=temp(c,elem,x.code,x.roots,x.owner);emit(c,"array_set("+a+","+i.code+",&"+val.code+");");return v;}
    if(n=="clear"){arity(e,0);emit(c,"iter_check("+a+"); "+a+"->len=0;");return v;}
    if(n=="reserve"){arity(e,1);auto i=getarg(c,e,0,c.cur,INT);emit(c,"reserve_array("+a+","+i.code+");");return v;}
    if(n=="swap"){arity(e,2);auto i=getarg(c,e,0,c.cur,INT),j=getarg(c,e,1,c.cur,INT);emit(c,"array_swap("+a+","+i.code+","+j.code+");");return v;}
    if(n=="slice"){arity(e,2);auto l=getarg(c,e,0,c.cur,INT),h=getarg(c,e,1,c.cur,INT);if(dynamic(elem))for(int r:v.roots)require(c,r,d.id,e->loc);return temp(c,v.type,"array_slice("+d.ptr+","+a+","+l.code+","+h.code+")",{d.id},d.id);}
    if(n=="equalsContent"){arity(e,1);auto b=getarg(c,e,0,c.cur,v.type);auto yes=temp(c,BOOL,a+"->len=="+b.code+"->len");std::string i=id("i");emit(c,"for(I "+i+"=0;"+yes.code+" && "+i+"<"+a+"->len;++"+i+"){");
        auto x=read_index(c,v,raw(INT,i),e->loc),y=read_index(c,b,raw(INT,i),e->loc);emit(c,yes.code+"=eq_"+std::to_string(elem)+"("+x.code+","+y.code+"); }");return yes;}
    if(n=="join"){
        arity(e,1);auto sep=getarg(c,e,0,c.cur,STR);auto acc=temp(c,array(INT),"array_new("+d.ptr+",1,0)",{d.id},d.id);std::string i=id("i");emit(c,"for(I "+i+"=0;"+i+"<"+a+"->len;++"+i+"){ if("+i+")append_s("+acc.code+","+sep.code+");");
        auto x=read_index(c,v,raw(INT,i),e->loc);emit(c,"append_fmt_"+std::to_string(elem)+"("+acc.code+","+x.code+"); }");return temp(c,STR,"finish("+acc.code+")",{d.id});
    }
    bool fold=n=="fold",map=n=="map",filter=n=="filter",each=n=="forEach",any=n=="any",all=n=="all",find=n=="find";
    if(!fold&&!map&&!filter&&!each&&!any&&!all&&!find)err(e->loc,"unknown Array method "+n);
    arity(e,fold?2:1);Value acc=fold?getarg(c,e,0,d,expected):unit();auto fn=getarg(c,e,fold?1:0,c.cur);
    if(fold){fits(c,acc,d,e->loc);acc=temp(c,acc.type,acc.code,acc.roots,acc.owner);if(dynamic(acc.type)){acc.roots={d.id};acc.owner=-1;}}
    if(any||all)acc=temp(c,BOOL,all?"true":"false");
    if(find)acc=result_case(c,option(elem),false,{},d,e->loc);
    std::string i=id("i"),end=id("n"),body;Context b=c;b.out=&body;Region r=child(b);b.cur=r;
    auto element=read_index(b,v,raw(INT,i),e->loc);
    std::vector<Value> args;if(fold)args.push_back(acc);args.push_back(element);
    int want=fold?acc.type:filter||any||all||find?BOOL:map&&expected>=0&&types[expected].k==ARRAY?types[expected].args[0]:-1;
    Value got=invoke(b,fn,args,map||fold?d:r,e->loc,want);
    if(map){if(got.type==NEVER){if(want<0)err(e->loc,"map needs result type");got=raw(want,"("+ct(want)+"){0}");}acc=new_array(c,got.type,d,a+"->len");push(b,acc,got,e->loc);}
    if(filter){type_is(got,BOOL,e->loc);acc=new_array(c,elem,d,a+"->len");if(got.type!=NEVER){emit(b,"if("+got.code+") {");push(b,acc,element,e->loc);emit(b,"}");}}
    if(fold){fits(b,got,d,e->loc);if(got.type!=NEVER)emit(b,acc.code+"="+got.code+";");acc.roots=merge(acc.roots,got.roots);if(got.owner!=acc.owner)acc.owner=-1;}
    if((any||all)&&got.type!=NEVER){type_is(got,BOOL,e->loc);emit(b,"if("+std::string(all?"!":"")+got.code+"){ "+acc.code+"="+(all?"false":"true")+"; drop("+r.ptr+"); break; }");}
    if(find&&got.type!=NEVER){type_is(got,BOOL,e->loc);fits(b,element,d,e->loc);emit(b,"if("+got.code+"){ "+acc.code+".tag=true; "+acc.code+".f0="+element.code+"; drop("+r.ptr+"); break; }");acc.roots=element.roots;}
    drop_region(b,r);emit(c,"++"+a+"->iter; I "+end+"="+a+"->len; for(I "+i+"=0;"+i+"<"+end+";++"+i+"){\n"+body+"}\n--"+a+"->iter;");
    return acc;
}
Value Compiler::union_method(Context& c,const E& e,Value v,Region d,int expected){
    Type t=types[v.type];bool opt=t.k==OPTION;std::string n=e->text,a=v.code;
    if(n=="isSome"||n=="isNone"||n=="isOk"||n=="isErr"){
        arity(e,0);if(opt!=(n=="isSome"||n=="isNone"))err(e->loc,"wrong case method");
        return temp(c,BOOL,std::string(n=="isNone"||n=="isErr"?"!":"")+a+".tag");
    }
    if(n=="unwrap"||n=="unwrapErr"){
        arity(e,0);bool errcase=n=="unwrapErr";if(opt&&errcase)err(e->loc,"Option has no Err");emit(c,"if("+std::string(errcase?"":"!")+a+".tag) fail(\"invalid unwrap\");");return extract(c,t.args[errcase?1:0],a+".f"+(errcase?"1":"0"),v);
    }
    if(n=="unwrapOr"){
        if(!opt)err(e->loc,"unwrapOr requires Option");
        arity(e,1);auto b=getarg(c,e,0,d,t.args[0]);return temp(c,b.type,"("+a+".tag?"+a+".f0:"+b.code+")",merge(dynamic(b.type)?v.roots:std::set<int>{},b.roots));
    }
    if(n=="match"){
        arity(e,2);auto yes=getarg(c,e,0,c.cur),no=getarg(c,e,1,c.cur);std::string aa,bb;Context ca=c;ca.out=&aa;Context cb=c;cb.out=&bb;
        auto x=invoke(ca,yes,{raw(t.args[0],a+".f0",dynamic(t.args[0])?v.roots:std::set<int>{})},d,e->loc,expected);
        std::vector<Value> arg;if(!opt)arg.push_back(raw(t.args[1],a+".f1",dynamic(t.args[1])?v.roots:std::set<int>{}));
        auto y=invoke(cb,no,arg,d,e->loc,x.type==NEVER?expected:x.type);
        int out=unify(x.type,y.type,e->loc);std::string r=id();if(out!=NEVER)emit(c,ct(out)+" "+r+";");
        emit(c,"if("+a+".tag){\n"+aa+(x.type==NEVER?"":r+"="+x.code+";")+"}else{\n"+bb+(y.type==NEVER?"":r+"="+y.code+";")+"}");
        return raw(out,out==NEVER?"":r,merge(x.roots,y.roots));
    }
    if(n=="map"){
        arity(e,1);auto f=getarg(c,e,0,c.cur);std::string body;Context b=c;b.out=&body;
        int want=expected>=0&&types[expected].k==t.k?types[expected].args[0]:-1;
        auto x=invoke(b,f,{raw(t.args[0],a+".f0",dynamic(t.args[0])?v.roots:std::set<int>{})},d,e->loc,want);
        if(x.type==NEVER){if(want<0)err(e->loc,"map requires value result");x=raw(want,"("+ct(want)+"){0}");}
        int out=opt?option(x.type):result(x.type,t.args[1]);std::string result=id();
        emit(c,ct(out)+" "+result+"={0}; if("+a+".tag){\n"+body+result+".tag=true; "+result+".f0="+x.code+";}"+(opt?"":"else "+result+".f1="+a+".f1;"));
        auto roots=x.roots;if(!opt&&dynamic(t.args[1]))roots=merge(roots,v.roots);return raw(out,result,roots);
    }
    err(e->loc,"unknown Option/Result method "+n);
}
Value Compiler::math(Context& c,const E& e,Region d){
    (void)d;std::string n=e->text;
    if(n=="gcd"||n=="lcm"){
        arity(e,2);Value a,b;
        if(e->args[0]->kind==Kind::Integer&&e->args[1]->kind!=Kind::Integer){b=getarg(c,e,1,c.cur);a=getarg(c,e,0,c.cur,b.type);}
        else{a=getarg(c,e,0,c.cur);b=getarg(c,e,1,c.cur,a.type);}
        if(a.type!=INT&&a.type!=UINT)err(e->loc,"gcd/lcm needs Int or UInt");
        std::string x=a.type==INT?"nonnegative("+a.code+")":a.code,y=a.type==INT?"nonnegative("+b.code+")":b.code;
        return temp(c,a.type,n+"_u("+x+","+y+(n=="lcm"?a.type==INT?",INT64_MAX":",UINT64_MAX":"")+")");
    }
    if(n=="powMod"){arity(e,3);auto a=getarg(c,e,0,c.cur,UINT),b=getarg(c,e,1,c.cur,UINT),m=getarg(c,e,2,c.cur,UINT);return temp(c,UINT,"powmod("+a.code+","+b.code+","+m.code+")");}
    if(n=="sqrt"||n=="sin"||n=="cos"||n=="exp"||n=="log"||n=="isNaN"||n=="isFinite"){arity(e,1);auto a=getarg(c,e,0,c.cur,FLOAT);return temp(c,n=="isNaN"||n=="isFinite"?BOOL:FLOAT,(n=="isNaN"?"isnan":n=="isFinite"?"isfinite":n)+"("+a.code+")");}
    err(e->loc,"unknown math function "+n);
}
Value Compiler::collection(Context& c,const E& e,Region d){
    std::string n=e->text;
    bool inplace=n=="sort"||n=="sortBy",sorted=n=="sorted"||n=="sortedBy",custom=n=="sortBy"||n=="sortedBy",lower=n=="lowerBound",upper=n=="upperBound";
    if(!inplace&&!sorted&&!lower&&!upper)err(e->loc,"unknown collections function "+n);
    arity(e,custom||lower||upper?2:1);Value input=data(getarg(c,e,0,inplace?d:c.cur),e->loc);if(types[input.type].k!=ARRAY)err(e->loc,"expected Array");
    owner(c,input);int elem=types[input.type].args[0];
    if(!custom&&!numeric(elem)&&elem!=STR)err(e->loc,"type has no default ordering");
    auto less=[&](Context& b,Value x,Value y,Value fn,Region r){
        if(custom){auto v=invoke(b,fn,{x,y},r,e->loc,BOOL);return v.type==NEVER?raw(BOOL,"false"):v;}
        return temp(b,BOOL,elem==STR?"str_cmp("+x.code+","+y.code+")<0":elem==FLOAT?"float_less("+x.code+","+y.code+")":x.code+"<"+y.code);
    };
    if(lower||upper){
        auto value=getarg(c,e,1,c.cur,elem);auto lo=temp(c,INT,"0"),hi=temp(c,INT,input.code+"->len");std::string mid=id("mid");emit(c,"while("+lo.code+"<"+hi.code+"){ I "+mid+"="+lo.code+"+("+hi.code+"-"+lo.code+")/2;");
        auto v=read_index(c,input,raw(INT,mid),e->loc);auto cmp=lower?less(c,v,value,{},c.cur):less(c,value,v,{},c.cur);
        emit(c,"if("+std::string(upper?"!":"")+cmp.code+") "+lo.code+"="+mid+"+1; else "+hi.code+"="+mid+"; }");return lo;
    }
    Value fn;if(custom)fn=getarg(c,e,1,c.cur);
    if(sorted&&dynamic(elem))for(int r:input.roots)require(c,r,d.id,e->loc);
    Value a=sorted?temp(c,input.type,"array_slice("+d.ptr+","+input.code+",0,"+input.code+"->len)",{d.id},d.id):input;
    std::string tmpregion=id("sr"),size=id("sn"),buf=id("buf"),width=id("w"),start=id("left"),mid=id("mid"),end=id("end"),i=id("i"),j=id("j"),k=id("k");
    if(sorted)emit(c,"++"+input.code+"->iter;");
    emit(c,"++"+a.code+"->iter; { Region "+tmpregion+"={0}; I "+size+"="+a.code+"->len; unsigned char* "+buf+"=alloc(&"+tmpregion+",bytes("+size+",sizeof("+ct(elem)+")));");
    emit(c,"for(I "+width+"=1;"+width+"<"+size+";){ for(I "+start+"=0;"+start+"<"+size+";){ I "+mid+"="+start+"+("+width+"<"+size+"-"+start+"?"+width+":"+size+"-"+start+"); I "+end+"="+mid+"+("+width+"<"+size+"-"+mid+"?"+width+":"+size+"-"+mid+"); I "+i+"="+start+","+j+"="+mid+","+k+"="+start+";");
    emit(c,"while("+i+"<"+mid+" && "+j+"<"+end+"){");
    auto x=read_index(c,a,raw(INT,j),e->loc),y=read_index(c,a,raw(INT,i),e->loc);Region r=child(c);auto cmp=less(c,x,y,fn,r);drop_region(c,r);
    std::string from=id("from");emit(c,"I "+from+"="+cmp.code+"?"+j+"++:"+i+"++; memcpy("+buf+"+bytes("+k+"++,sizeof("+ct(elem)+")),"+a.code+"->data+bytes("+from+",sizeof("+ct(elem)+")),sizeof("+ct(elem)+")); }");
    emit(c,"while("+i+"<"+mid+"){memcpy("+buf+"+bytes("+k+"++,sizeof("+ct(elem)+")),"+a.code+"->data+bytes("+i+"++,sizeof("+ct(elem)+")),sizeof("+ct(elem)+"));} while("+j+"<"+end+"){memcpy("+buf+"+bytes("+k+"++,sizeof("+ct(elem)+")),"+a.code+"->data+bytes("+j+"++,sizeof("+ct(elem)+")),sizeof("+ct(elem)+"));} "+start+"="+end+"; } memcpy("+a.code+"->data,"+buf+",bytes("+size+",sizeof("+ct(elem)+"))); if("+width+">"+size+"/2)break; "+width+"*=2; } drop(&"+tmpregion+"); } --"+a.code+"->iter;");
    if(sorted)emit(c,"--"+input.code+"->iter;");
    return a;
}
std::string Compiler::generate_support(){
    std::string out;
    for(int i=0;i<(int)types.size();i++){
        Type t=types[i];
        if(t.k==TUPLE||t.k==RECORD||t.k==OPTION||t.k==RESULT){
            out+="typedef struct { ";
            if(t.k==OPTION||t.k==RESULT)out+="bool tag; ";
            if(t.args.empty())out+="unsigned char unit; ";
            for(size_t j=0;j<t.args.size();j++)out+=ct(t.args[j])+" f"+std::to_string(j)+"; ";
            out+="} "+ct(i)+";\n";
        }
    }
    for(int i=0;i<(int)types.size();i++)if(i!=NEVER){
        std::string type=ct(i),n=std::to_string(i);
        out+="static bool eq_"+n+"("+type+" a,"+type+" b);\n";
        out+="static "+type+" copy_"+n+"(Region* r,"+type+" x);\n";
        out+="static void append_fmt_"+n+"(Arr* b,"+type+" x);\n";
        out+="static S format_"+n+"(Region* r,"+type+" x);\n";
    }
    for(int i=0;i<(int)types.size();i++)if(i!=NEVER){
        Type t=types[i];std::string type=ct(i),n=std::to_string(i),eq,cp,fmt;
        auto append=[&](std::string_view s){fmt+="append_s(b,"+sl(s)+");";};
        auto format_child=[&](int child,std::string expr){fmt+="append_fmt_"+std::to_string(child)+"(b,"+expr+");";};
        switch(t.k){
            case UNIT:eq="return true;";cp="return x;";append("()");break;
            case INT:case WIDE:eq="return a==b;";cp="return x;";fmt="append_s(b,int_text(b->owner,(X)x));";break;
            case UINT:eq="return a==b;";cp="return x;";fmt="append_s(b,uint_text(b->owner,(UX)x,false));";break;
            case FLOAT:eq="return a==b;";cp="return x;";fmt="append_s(b,float_text(b->owner,x));";break;
            case BOOL:eq="return a==b;";cp="return x;";fmt="append_s(b,x?LIT(\"true\"):LIT(\"false\"));";break;
            case STR:eq="return str_cmp(a,b)==0;";cp="return str_copy(r,x);";fmt="append_s(b,x);";break;
            case ARRAY:{
                int e=t.args[0];std::string c=ct(e),j=std::to_string(e);
                eq="return a==b;";
                cp="Arr* a=array_new(r,sizeof("+c+"),x->len); for(I i=0;i<x->len;i++){"+c+" v; array_get(x,i,&v); v=copy_"+j+"(r,v);push_raw(a,&v);} return a;";
                append("[");fmt+="for(I i=0;i<x->len;i++){if(i)append_s(b,LIT(\", \")); "+c+" v; array_get(x,i,&v); ";format_child(e,"v");fmt+="}";append("]");break;
            }
            case CELL:{
                int e=t.args[0];std::string c=ct(e),j=std::to_string(e);eq="return a==b;";
                cp=c+" v; memcpy(&v,x->data,sizeof(v));v=copy_"+j+"(r,v);return cell_new(r,sizeof(v),&v);";
                append("Cell(");fmt+=c+" v; memcpy(&v,x->data,sizeof(v));";format_child(e,"v");append(")");break;
            }
            case OPTION:case RESULT:{
                bool opt=t.k==OPTION;int a=t.args[0];std::string f="eq_"+std::to_string(a)+"(a.f0,b.f0)";
                eq="if(a.tag!=b.tag)return false;if(a.tag)return "+f+";";if(opt)eq+="return true;";else eq+="return eq_"+std::to_string(t.args[1])+"(a.f1,b.f1);";
                cp="if(x.tag)x.f0=copy_"+std::to_string(a)+"(r,x.f0);";if(!opt)cp+="else x.f1=copy_"+std::to_string(t.args[1])+"(r,x.f1);";cp+="return x;";
                fmt="if(x.tag){";append(opt?"Some(":"Ok(");format_child(a,"x.f0");append(")");fmt+="}else{";if(opt)append("None");else{append("Err(");format_child(t.args[1],"x.f1");append(")");}fmt+="}";break;
            }
            case TUPLE:case RECORD:{
                eq="return true";cp="";
                append(t.k==TUPLE?"(":t.name+"{");
                for(size_t j=0;j<t.args.size();j++){
                    std::string field=".f"+std::to_string(j),child=std::to_string(t.args[j]);
                    eq+="&&eq_"+child+"(a"+field+",b"+field+")";
                    cp+="x"+field+"=copy_"+child+"(r,x"+field+");";
                    if(j)append(", ");
                    if(t.k==RECORD)append(t.fields[j]+": ");
                    format_child(t.args[j],"x"+field);
                }
                eq+=";";cp+="return x;";
                if(t.k==TUPLE&&t.args.size()==1)append(",");
                append(t.k==TUPLE?")":"}");break;
            }
            default:break;
        }
        out+="static bool eq_"+n+"("+type+" a,"+type+" b){"+eq+"}\n";
        out+="static "+type+" copy_"+n+"(Region* r,"+type+" x){"+cp+"}\n";
        out+="static void append_fmt_"+n+"(Arr* b,"+type+" x){"+fmt+"}\n";
        out+="static S format_"+n+"(Region* r,"+type+" x){Arr* b=array_new(r,1,0);append_fmt_"+n+"(b,x);return finish(b);}\n";
    }
    return out;
}
std::string Compiler::run(){
    Module m;m.name="@main";m.path=entry;m.root=parse(read_file(entry.string()),entry.string());
    modules.emplace(m.name,std::move(m));register_module(modules.at("@main"));
    int r=root();Context c{&maincode,{},Region{r,"&top"},"@main",{},{}};
    validate_concrete(c);
    Value v=eval(c,modules.at("@main").entry,c.cur);fits(c,v,c.cur,modules.at("@main").root->loc);
    std::string source=runtime;source+="\n"+generate_support();
    for(auto& [k,f]:specials)source+=f.proto+";\n";
    for(auto& [k,f]:specials)source+=f.body;
    source+="int main(void){\n#ifdef _WIN32\n_setmode(_fileno(stdin),_O_BINARY);_setmode(_fileno(stdout),_O_BINARY);\n#endif\nRegion top={0};\n"+maincode+"drop(&top); if(fflush(stdout)==EOF) fail(\"output failed\"); return 0;\n}\n";
    return source;
}
} // namespace
std::string compile(const std::filesystem::path& path,const std::vector<std::filesystem::path>& search){return Compiler(path,search).run();}
} // namespace mh
