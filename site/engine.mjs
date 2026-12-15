// Browser execution model for Method Hell. This is an AST interpreter, not JS eval.
// Native hellc remains authoritative for static typing, regions and machine code.
const encode = new TextEncoder(), decode = new TextDecoder();
const T = (name, ...args) => ({name, args});
const primitives = new Set(['Int','UInt','Int128','Float','Bool','String','Unit','Never']);
const key = t => t.name + (t.name === 'Fn' ? '' : t.args.length ? '<'+t.args.map(key).join(',')+'>' : '');
const V = (type,data) => ({type,data});
const scalar = (name,data) => V(T(name),data);
const unit = () => scalar('Unit',null), bool = x => scalar('Bool',!!x), int = x => scalar('Int',BigInt(x));
const str = s => scalar('String',typeof s === 'string' ? encode.encode(s) : s);
const text = v => decode.decode(expect(v,'String').data);
function problem(message, token) { throw new Error(token ? `${token.line}:${token.col}: ${message}` : message); }
function expect(v,name) { if (!v || v.type.name !== name) problem('Expected '+name+', got '+(v?key(v.type):'nothing')); return v; }
function same(a,b) { if(key(a.type)!==key(b.type)) problem('Type mismatch: '+key(a.type)+' / '+key(b.type)); }
function size(v) { const n=expect(v,'Int').data; if(n<0n||n>1000000n) problem('Invalid size or browser limit (1,000,000 elements)');return Number(n); }
function index(v,n,allowEnd=false){const i=expect(v,'Int').data;if(i<0n||i>BigInt(n)||(!allowEnd&&i===BigInt(n)))problem('Index out of range');return Number(i);}
function numtype(t){return ['Int','UInt','Int128','Float'].includes(t.name);}
function signed(t){return t.name!=='UInt';}
function width(t){return t.name==='Int128'?128:64;}
function integer(t,n,check=false){const w=width(t);const u=signed(t)?BigInt.asIntN(w,n):BigInt.asUintN(w,n);if(check&&u!==n)problem('Integer out of range for '+t.name);return V(t,u);}
function array(t,items){return V(T('Array',t),{items,capacity:items.length,iter:0});}
function tuple(items){return items.length?V(T('Tuple',...items.map(x=>x.type)),items):unit();}
function option(t,value){return V(T('Option',t),{ok:value!==undefined,value});}
function result(t,e,ok,value){return V(T('Result',t,e),{ok,value});}
function parseType(s){
    let i=0;
    const ws=()=>{while(/\s/.test(s[i]||'')&&i<s.length)i++;};
    const eat=x=>{ws();if(s.startsWith(x,i)){i+=x.length;return true;}return false;};
    function parse(){ws();let m=s.slice(i).match(/^\$?[A-Za-z_][\w]*(?:\.[A-Za-z_][\w]*)*/);if(!m)problem('Invalid type: '+s);i+=m[0].length;const n=m[0],a=[];
        if(n==='Fn'){if(!eat('('))problem('Invalid function type');if(!eat(')')){do{a.push(parse());}while(eat(','));if(!eat(')'))problem('Expected )');}if(!eat('->'))problem('Expected ->');a.push(parse());return T(n,...a);}
        if(eat('<')){if(!eat('>')){do{a.push(parse());}while(eat(','));if(!eat('>'))problem('Expected >');}}
        return n==='Tuple'&&!a.length?T('Unit'):T(n,...a);
    }const t=parse();ws();if(i!==s.length)problem('Invalid type: '+s);return t;
}
export function tokenize(source){
    const tokens=[];let p=0,line=1,col=1;
    const take=s=>{for(const ch of s){if(ch==='\n'){line++;col=1;}else col++;}p+=s.length;};
    while(p<source.length){
        const r=source.slice(p),loc={line,col};let m;
        if((m=r.match(/^\s+/))||(m=r.match(/^\/\/[^\r\n]*/))){take(m[0]);continue;}
        if(r.startsWith('/*')){const end=r.indexOf('*/',2);if(end<0)problem('Unclosed comment',loc);take(r.slice(0,end+2));continue;}
        if((m=r.match(/^-?(?:0|[1-9]\d*)(?:\.\d+(?:[eE][+-]?\d+)?|[eE][+-]?\d+)?/))){const s=m[0];tokens.push({...loc,k:/[.eE]/.test(s)?'float':'int',v:s});take(s);continue;}
        if(r[0]==='"'){
            let i=1;for(;i<r.length;i++){if(r[i]==='\\'){i++;continue;}if(r[i]==='"')break;if(r.charCodeAt(i)<32)problem('Control byte in string',loc);}
            if(i>=r.length)problem('Unclosed string',loc);const raw=r.slice(0,i+1);let value;
            try{value=JSON.parse(raw.replace(/\\(\\|0)/g,(_,x)=>x==='0'?'\\u0000':'\\\\'));}catch{problem('Invalid string escape',loc);}
            tokens.push({...loc,k:'string',v:value});take(raw);continue;
        }
        if((m=r.match(/^[A-Za-z_][A-Za-z0-9_]*/))){tokens.push({...loc,k:'id',v:m[0]});take(m[0]);continue;}
        const sym=r.startsWith('=>')?'=>':r[0];if(!['=>','(',')','[',']','.',',',';'].includes(sym))problem('Unexpected token '+sym,loc);
        tokens.push({...loc,k:sym,v:sym});take(sym);
    }
    tokens.push({k:'eof',line,col,v:''});return tokens;
}
export function parse(source){
    const tokens=tokenize(source),matches=new Map(),stack=[];let p=0;
    for(let i=0;i<tokens.length;i++){const k=tokens[i].k;if(k==='('||k==='[')stack.push(i);else if(k===')'||k===']'){const j=stack.pop();if(j===undefined||tokens[j].k!==(k===')'?'(':'['))problem('Unmatched bracket',tokens[i]);matches.set(j,i);}}
    if(stack.length)problem('Unclosed bracket',tokens[stack.at(-1)]);
    const peek=()=>tokens[p],eat=k=>peek().k===k?tokens[p++]:null,need=k=>eat(k)||problem('Expected '+k,peek());
    function list(end,fn){const xs=[];while(peek().k!==end){xs.push(fn());if(!eat(','))break;}need(end);return xs;}
    function pattern(){if(eat('[')){const xs=list(']',pattern);if(!xs.length)problem('Empty pattern',peek());return xs;}const t=need('id');if(['Hell','true','false'].includes(t.v))problem('Reserved binding',t);return t.v;}
    function expr(){
        const loc=peek();if((loc.k==='id'&&tokens[p+1].k==='=>')||(loc.k==='('&&tokens[matches.get(p)+1]?.k==='=>')){
            let ps;if(eat('('))ps=list(')',pattern);else ps=[pattern()];need('=>');const names=new Set();
            function namesOf(x){if(Array.isArray(x))x.forEach(namesOf);else if(x!=='_'){if(names.has(x))problem('Duplicate binding '+x,loc);names.add(x);}}
            ps.forEach(namesOf);return {k:'lambda',ps,body:expr(),loc};
        }
        let x;if(eat('(')){x=expr();need(')');}
        else if(eat('['))x={k:'array',args:list(']',expr),loc};
        else if(['int','float','string','id'].includes(loc.k)){p++;x={k:loc.k,v:loc.v,loc};if(loc.k==='id'&&['true','false'].includes(loc.v))x.k='bool';}
        else problem('Expected expression',loc);
        while(eat('.')){const name=need('id');need('(');x={k:'call',recv:x,name:name.v,args:list(')',expr),loc:name};}return x;
    }
    const e=expr();eat(';');need('eof');return e;
}
function chain(node){if(node.k!=='call')return [node];return [...chain(node.recv),node];}
const litStr=n=>n.k==='string'?n.v:problem('Expected string literal',n.loc);
const litArray=n=>n.k==='array'?n.args:problem('Expected array literal',n.loc);
const typesOf=n=>litArray(n).map(x=>parseType(litStr(x)));
const ctor=(v,name)=>v.type.name===name;
const formatFloat=n=>Number.isNaN(n)?'NaN':n===Infinity?'Infinity':n===-Infinity?'-Infinity':Object.is(n,-0)?'-0':String(n);
function show(v){
    const {type:t,data:d}=v;
    switch(t.name){
        case 'String':return decode.decode(d);
        case 'Unit':return '()';
        case 'Float':return formatFloat(d);
        case 'Array':return '['+d.items.map(show).join(', ')+']';
        case 'Tuple':return '('+d.map(show).join(', ')+(d.length===1?',':'')+')';
        case 'Cell':return 'Cell('+show(d.value)+')';
        case 'Option':return d.ok?'Some('+show(d.value)+')':'None';
        case 'Result':return (d.ok?'Ok(':'Err(')+show(d.value)+')';
        case 'Fn':problem('Function is not a runtime value');
        default:if(d?.decl)return key(t)+'{'+d.decl.fields.map(([n],i)=>n+': '+show(d.values[i])).join(', ')+'}';return String(d);
    }
}
function equal(a,b){same(a,b);const n=a.type.name,x=a.data,y=b.data;
    if(n==='String')return cmpBytes(x,y)===0;
    if(n==='Tuple')return x.every((v,i)=>equal(v,y[i]));
    if(n==='Option'||n==='Result')return x.ok===y.ok&&(x.value===undefined||equal(x.value,y.value));
    if(x?.decl)return x.values.every((v,i)=>equal(v,y.values[i]));
    return x===y;
}
function deepCopy(v){
    const {type:t,data:d}=v;
    if(t.name==='Array')return array(t.args[0],d.items.map(deepCopy));
    if(t.name==='Cell')return V(t,{value:deepCopy(d.value)});
    if(t.name==='Tuple')return tuple(d.map(deepCopy));
    if(t.name==='Option'||t.name==='Result')return V(t,{ok:d.ok,value:d.value===undefined?undefined:deepCopy(d.value)});
    if(t.name==='String')return str(d.slice());
    if(d?.decl)return V(t,{decl:d.decl,values:d.values.map(deepCopy)});
    return v;
}
function cmpBytes(a,b){for(let i=0;i<Math.min(a.length,b.length);i++)if(a[i]!==b[i])return a[i]-b[i];return a.length-b.length;}
function parseNumber(t,s){const v=s.replace(/^[\t-\r ]+|[\t-\r ]+$/g,'');try{
    if(t.name==='Float'){if(!/^[+-]?\d+(?:\.\d+)?(?:[eE][+-]?\d+)?$/.test(v)||!Number.isFinite(Number(v)))return;return V(t,Number(v));}
    if(!/^[+-]?\d+$/.test(v)||(t.name==='UInt'&&v.startsWith('-')))return;return integer(t,BigInt(v),true);
}catch{return undefined;}}
function tokenizeString(v){const a=[];let start=-1;for(let i=0;i<=v.length;i++){const c=v[i],space=i===v.length||c===32||(c>=9&&c<=13);if(!space&&start<0)start=i;if(space&&start>=0){a.push(str(v.slice(start,i)));start=-1;}}return a;}
function compare(a,b,sort=false){same(a,b);const n=a.type.name;if(n==='String')return cmpBytes(a.data,b.data);if(!numtype(a.type))problem('No ordering for '+key(a.type));if(sort&&n==='Float'){if(Number.isNaN(a.data))return Number.isNaN(b.data)?0:1;if(Number.isNaN(b.data))return -1;}return a.data<b.data?-1:a.data>b.data?1:a.data===b.data?0:NaN;}
function envWith(base){return new Map(base);}
function bind(env,p,v){if(Array.isArray(p)){const xs=v.type.name==='Tuple'?v.data:expect(v,'Array').data.items;if(xs.length<p.length)problem('Destructure index out of range');p.forEach((k,i)=>bind(env,k,xs[i]));}else if(p!=='_'){if(v.type.name==='Namespace')problem('Cannot bind namespace');env.set(p,v);}}
function checkType(t,value){if(!t||t.name.startsWith('$')||t.name==='Fn'&&value.type.name==='Fn')return value;if(key(t)!==key(value.type))problem('Expected '+key(t)+', got '+key(value.type));return value;}
function arity(args,n){if(args.length!==n)problem('Expected '+n+' arguments, got '+args.length);}
function collectionMutation(v){if(v.data.iter)problem('Mutation during iteration');}
function withIter(v,f){v.data.iter++;try{return f(v.data.items);}finally{v.data.iter--;}}
export function run(source,input='',libraries={},limits={}){
    let remaining=limits.steps??4000000,output='',stdin=str(input);
    const mods=new Map(),loading=new Set();
    const tick=()=>{if(--remaining<0)problem('Browser execution step limit exceeded');};
    const emit=v=>{output+=v;if(output.length>1000000)problem('Browser output limit exceeded');};
    function moduleOf(name){if(mods.has(name))return mods.get(name);if(loading.has(name))problem('Cyclic module import');if(!Object.hasOwn(libraries,name))problem('Unknown module '+name);loading.add(name);const m=register(parse(libraries[name]),name);mods.set(name,m);loading.delete(name);return m;}
    function resolve(t,c,sub=c.subs){if(t.name.startsWith('$'))return sub.get(t.name)||t;const a=t.args.map(x=>resolve(x,c,sub));let name=t.name;
        if(!primitives.has(name)&&!['Array','Cell','Option','Result','Tuple','Fn'].includes(name)){
            if(name.includes('.')){const p=name.lastIndexOf('.'),m=moduleOf(name.slice(0,p)),r=m.records.get(name.slice(p+1));if(!r||!m.exports.has(r.name))problem('Unknown or private Record '+name);}
            else if(c.mod.name&&c.mod.records.has(name))name=c.mod.name+'.'+name;
        }return T(name,...a);
    }
    function unify(t,actual,c,sub){if(t.name.startsWith('$')){if(sub.has(t.name)&&key(sub.get(t.name))!==key(actual))problem('Inconsistent '+t.name);sub.set(t.name,actual);return;}if(t.name==='Fn'){if(actual.name!=='Fn')problem('Expected static function');return;}const r=resolve(t,c,sub);if(r.name!==actual.name||r.args.length!==actual.args.length)problem('Expected '+key(r)+', got '+key(actual));for(let i=0;i<t.args.length;i++)unify(t.args[i],actual.args[i],c,sub);}
    const ctx=(mod,env=new Map(),subs=new Map())=>({mod,env,subs});
    const ns=(n,mod)=>scalar('Namespace',{name:n,mod});
    function recordDecl(t,c){let m=c.mod,n=t.name;if(n.includes('.')){const p=n.lastIndexOf('.');m=moduleOf(n.slice(0,p));n=n.slice(p+1);if(m!==c.mod&&!m.exports.has(n))problem('Private Record '+n);}const r=m.records.get(n);if(!r)problem('Unknown Record '+n);return r;}
    function construct(t,args,c){const r=recordDecl(t,c),sub=new Map(r.params.map((x,i)=>[x,t.args[i]])),rc=ctx(r.mod,new Map(),sub);
        arity(args,r.fields.length);return V(resolve(t,c),{decl:r,values:r.fields.map(([,ty],i)=>ev(args[i],c,resolve(ty,rc)))});
    }
    function register(root,name){
        const m={name,records:new Map(),funcs:new Map(),methods:new Map(),exports:new Set(),entry:null};
        const list=chain(root);if(list[0]?.k!=='id'||list[0].v!=='Hell'||list[1]?.name!=='module'){if(name)problem('Library requires Hell.module()');m.entry=root;return m;}
        for(const n of list.slice(2)){const a=n.args;
            if(n.name==='record'){arity(a,2);const ty=parseType(litStr(a[0]));if(m.records.has(ty.name)||m.funcs.has(ty.name))problem('Duplicate declaration '+ty.name);m.records.set(ty.name,{name:ty.name,params:ty.args.map(x=>x.name),fields:litArray(a[1]).map(x=>{const f=litArray(x);arity(f,2);return [litStr(f[0]),parseType(litStr(f[1]))];}),mod:m});}
            else if(['function','recursiveFunction','method','recursiveMethod'].includes(n.name)){const meth=n.name.toLowerCase().endsWith('method'),i=meth?1:0;arity(a,4+i);const decl={name:litStr(a[i]),params:typesOf(a[i+1]),ret:parseType(litStr(a[i+2])),fn:a[i+3],mod:m,meth,recursive:n.name.startsWith('recursive'),receiver:meth?parseType(litStr(a[0])):null};if(decl.fn.k!=='lambda')problem('Expected lambda',decl.fn.loc);const table=meth?m.methods:m.funcs,k=meth?decl.receiver.name+'.'+decl.name:decl.name;if(table.has(k))problem('Duplicate declaration '+k);table.set(k,decl);}
            else if(n.name==='export'){arity(a,1);m.exports.add(litStr(a[0]));}
            else if(n.name==='run'){arity(a,1);if(name||m.entry||a[0].k!=='lambda'||a[0].ps.length)problem('Invalid run declaration');m.entry=a[0].body;}
            else problem('Unknown declaration '+n.name,n.loc);
        }
        if(!name&&!m.entry)problem('Missing run');return m;
    }
    function invoke(f,args,expected,spread=false){tick();expect(f,'Fn');const d=f.data;let values=args;if(spread&&values.length===1&&values[0].type.name==='Tuple'&&d.node.ps.length>1)values=values[0].data;
        if(d.rec){arity(values,d.rec.params.length);values=values.map((v,i)=>checkType(d.rec.params[i],v));values=[f,...values];expected=d.rec.ret;}
        if(d.signature){arity(values,d.signature.args.length-1);values=values.map((v,i)=>checkType(d.signature.args[i],v));expected=d.signature.args.at(-1);}
        arity(values,d.node.ps.length);const c=ctx(d.ctx.mod,envWith(d.ctx.env),new Map(d.ctx.subs));d.node.ps.forEach((p,i)=>bind(c.env,p,values[i]));return ev(d.node.body,c,expected);
    }
    function invokeNamed(f,receiver,args,c,expected){const sub=new Map(),fc=ctx(f.mod,new Map(),sub);arity(args,f.params.length);
        if(receiver)unify(f.receiver,receiver.type,fc,sub);
        const a=[];for(let i=0;i<args.length;i++){const t=resolve(f.params[i],fc);const x=ev(args[i],c,t.name.startsWith('$')?undefined:t);unify(f.params[i],x.type,fc,sub);a.push(x);}
        // A concrete callback signature conveys argument/return context. Generic
        // callback results are unified when the named body returns.
        for(let i=0;i<a.length;i++)if(f.params[i].name==='Fn'){const sig=resolve(f.params[i],fc);if(!sig.args.some(x=>x.name.startsWith('$')))a[i]=V(a[i].type,{...a[i].data,signature:sig});}
        const values=receiver?[receiver,...a]:a;arity(values,f.fn.ps.length);f.fn.ps.forEach((p,i)=>bind(fc.env,p,values[i]));
        const ret=resolve(f.ret,fc);const out=ev(f.fn.body,fc,ret.name.startsWith('$')?undefined:ret);unify(f.ret,out.type,fc,sub);return checkType(expected,out);
    }
    function ev(node,c,expected){tick();let v;
        if(expected)expected=resolve(expected,c);
        switch(node.k){
            case 'int':{const t=expected&&['Int','UInt','Int128'].includes(expected.name)?expected:T('Int');v=integer(t,BigInt(node.v),true);break;}
            case 'float':v=scalar('Float',Number(node.v));break;
            case 'bool':v=bool(node.v==='true');break;
            case 'string':v=str(node.v);break;
            case 'id':if(node.v==='Hell')v=ns('Hell',c.mod);else if(!c.env.has(node.v))problem('Unknown identifier '+node.v,node.loc);else v=c.env.get(node.v);break;
            case 'lambda':v=V(T('Fn'),{node,ctx:ctx(c.mod,envWith(c.env),new Map(c.subs))});break;
            case 'array':{let t=expected?.name==='Array'?expected.args[0]:undefined;const a=[];for(const e of node.args){const x=ev(e,c,t);t??=x.type;checkType(t,x);a.push(x);}if(!t)problem('Empty array requires type',node.loc);v=array(t,a);break;}
            case 'call':{const r=ev(node.recv,c);v=call(node,r,c,expected);break;}
            default:problem('Unknown expression',node.loc);
        }return checkType(expected,v);
    }
    function call(n,v,c,want){
        const name=n.name,args=n.args,arg=(i,t)=>ev(args[i],c,t),a=n=>arity(args,n),t=v.type,d=v.data,k=t.name;
        if(k==='Namespace'){
            if(d.name==='Hell'){
                switch(name){
                    case 'value':a(1);return arg(0,want);
                    case 'values':return tuple(args.map((x,i)=>ev(x,c,want?.name==='Tuple'?want.args[i]:undefined)));
                    case 'let':{const f=arg(0);return invoke(f,args.slice(1).map(x=>ev(x,c)),want);}
                    case 'unit':a(0);return unit();
                    case 'stdin':a(0);{const s=stdin;stdin=str('');return s;}
                    case 'panic':a(1);problem(text(arg(0)));
                    case 'range':{a(2);const l=arg(0,T('Int')),r=arg(1,T('Int'));return range(l,r,false);}
                    case 'array':{a(2);const len=size(arg(0,T('Int'))),x=arg(1,want?.args[0]);return array(x.type,Array(len).fill(x));}
                    case 'empty':a(1);return array(resolve(parseType(litStr(args[0])),c),[]);
                    case 'generate':{a(2);const len=size(arg(0,T('Int'))),f=arg(1);let ty=want?.args[0],xs=[];for(let i=0;i<len;i++){const x=invoke(f,[int(i)],ty);ty??=x.type;xs.push(x);}if(!ty)problem('Empty generate requires result type');return array(ty,xs);}
                    case 'cell':{a(1);const x=arg(0,want?.args[0]);return V(T('Cell',x.type),{value:x});}
                    case 'some':{a(1);const x=arg(0,want?.args[0]);return option(x.type,x);}
                    case 'none':a(1);return option(resolve(parseType(litStr(args[0])),c));
                    case 'ok':case 'err':{a(2);const other=resolve(parseType(litStr(args[0])),c),ok=name==='ok',x=arg(1,want?.args[ok?0:1]);return ok?result(x.type,other,true,x):result(other,x.type,false,x);}
                    case 'while':{a(2);const test=arg(0),body=arg(1);while(expect(invoke(test,[]),'Bool').data){tick();invoke(body,[]);}return unit();}
                    case 'import':{a(1);const mod=litStr(args[0]);return ['math','collections'].includes(mod)?ns(mod):ns('module',moduleOf(mod));}
                    case 'local':a(0);return ns('module',c.mod);
                    case 'new':{const ty=resolve(parseType(litStr(args[0])),c);return construct(ty,args.slice(1),c);}
                }
            }
            if(d.name==='math')return math(name,args,c);
            if(d.name==='collections')return collections(name,args,c);
            if(d.name==='module'){const f=d.mod.funcs.get(name);if(!f||(d.mod!==c.mod&&!d.mod.exports.has(name)))problem('Unknown or private function '+name);return invokeNamed(f,null,args,c,want);}
            problem('Unknown namespace method '+name,n.loc);
        }
        if(name==='let'){a(1);return invoke(arg(0),[v],want,true);}
        if(k==='Fn'){
            if(name==='recursive'){a(2);return V(t,{...d,rec:{params:typesOf(args[0]).map(x=>resolve(x,c)),ret:resolve(parseType(litStr(args[1])),c)}});}
            if(name==='call'){const sig=d.rec?.params||d.signature?.args.slice(0,-1);return invoke(v,args.map((x,i)=>ev(x,c,sig?.[i])),want);}
            problem('Unknown static function method '+name);
        }
        if(['print','stdout','toString','copy'].includes(name)){a(0);if(name==='copy')return deepCopy(v);if(name==='toString')return str(show(v));emit(show(v)+'\n');return unit();}
        if(['eq','ne'].includes(name)){a(1);return bool(equal(v,arg(0,t))===(name==='eq'));}
        if(name==='while'){a(2);const test=arg(0),body=arg(1);let x=v;while(expect(invoke(test,[x]),'Bool').data){tick();x=invoke(body,[x],t);}return x;}
        if(numtype(t))return numeric(name,v,args,c);
        if(k==='Bool'){switch(name){
            case 'not':a(0);return bool(!d);
            case 'and':case 'or':case 'xor':{a(1);const x=arg(0,t).data;return bool(name==='and'?d&&x:name==='or'?d||x:d!==x);}
            case 'andThen':case 'orElse':{a(1);const f=arg(0);return name==='andThen'&&!d||name==='orElse'&&d?v:invoke(f,[],T('Bool'));}
            case 'ifElse':{a(2);const f=arg(0),g=arg(1);return invoke(d?f:g,[],want);}
            case 'select':{a(2);const x=arg(0,want),y=arg(1,x.type);return d?x:y;}
            case 'then':{a(1);const f=arg(0);if(d)invoke(f,[]);return unit();}
        }}
        if(k==='String')return stringMethod(name,v,args,c);
        if(k==='Array')return arrayMethod(name,v,args,c,want);
        if(k==='Tuple'){if(name==='at'){a(1);if(args[0].k!=='int')problem('Tuple.at requires a literal');return d[index(arg(0,T('Int')),d.length)];}if(name==='len'){a(0);return int(d.length);}}
        if(k==='Cell'){if(name==='get'){a(0);return d.value;}if(name==='set'){a(1);d.value=arg(0,t.args[0]);return v;}}
        if(k==='Option'||k==='Result'){
            if(['isSome','isNone','isOk','isErr'].includes(name)){a(0);if((k==='Option')!==['isSome','isNone'].includes(name))problem('Incorrect variant method');return bool(d.ok===['isSome','isOk'].includes(name));}
            if(name==='unwrap'||name==='unwrapErr'){a(0);if(d.ok!==(name==='unwrap')||d.value===undefined)problem('Invalid unwrap');return d.value;}
            if(name==='unwrapOr'&&k==='Option'){a(1);const x=arg(0,t.args[0]);return d.ok?d.value:x;}
            if(name==='match'){a(2);const yes=arg(0),no=arg(1);return invoke(d.ok?yes:no,d.value===undefined?[]:[d.value],want);}
            if(name==='map'){a(1);const f=arg(0);if(d.ok){const x=invoke(f,[d.value],want?.args[0]);return k==='Option'?option(x.type,x):result(x.type,t.args[1],true,x);}return V(T(k,want?.args[0]||t.args[0],...t.args.slice(1)),d);}
        }
        if(d?.decl){const r=d.decl,i=r.fields.findIndex(([field])=>field===name);
            if(i>=0){a(0);return d.values[i];}
            if(name==='with'){a(2);const field=litStr(args[0]),i=r.fields.findIndex(([x])=>x===field);if(i<0)problem('Unknown field '+field);const values=d.values.slice();values[i]=arg(1,values[i].type);return V(t,{decl:r,values});}
            const f=r.mod.methods.get(r.name+'.'+name);if(f)return invokeNamed(f,v,args,c,want);
        }
        problem('Unknown method '+key(t)+'.'+name,n.loc);
    }
    function range(l,r,inclusive){const n=r.data-l.data+(inclusive?1n:0n);const len=size(int(n<0n?0n:n));return array(T('Int'),Array.from({length:len},(_,i)=>int(l.data+BigInt(i))));}
    function numeric(name,v,args,c){const t=v.type,x=v.data,k=t.name,fl=k==='Float',a=n=>arity(args,n),arg=(i,ty=t)=>ev(args[i],c,ty);
        if(name==='as'){a(1);const ty=resolve(parseType(litStr(args[0])),c);if(!numtype(ty))problem('Expected numeric conversion');if(ty.name==='Float')return V(ty,Number(x));if(typeof x==='number'&&!Number.isFinite(x))problem('Invalid conversion');return integer(ty,typeof x==='number'?BigInt(Math.trunc(x)):x,true);}
        if(name==='to'&&k==='Int'){a(1);return range(v,arg(0),true);}
        if(name==='neg'||name==='abs'||name==='bitNot'){a(0);if(name==='bitNot'){if(fl)problem('Expected integer');return integer(t,~x);}if(k==='UInt')problem('Expected signed number');const y=name==='neg'?-x:x<0?-x:x;if(fl)return V(t,name==='abs'?Math.abs(x):y);return integer(t,y,name==='abs');}
        if(name==='shl'||name==='shr'){a(1);if(fl)problem('Expected integer');const shift=arg(0,T('Int')).data;if(shift<0n||shift>=BigInt(width(t)))problem('Invalid shift');return integer(t,name==='shl'?x<<shift:x>>shift);}
        a(1);const y=arg(0).data;if(name==='lt')return bool(x<y);if(name==='le')return bool(x<=y);if(name==='gt')return bool(x>y);if(name==='ge')return bool(x>=y);
        if(name==='min'||name==='max')return V(t,fl?(name==='min'?Math.min(x,y):Math.max(x,y)):(name==='min'?(x<y?x:y):(x>y?x:y)));
        let z;switch(name){case 'add':z=x+y;break;case 'sub':z=x-y;break;case 'mul':z=x*y;break;case 'div':case 'mod':if(fl&&name==='mod')problem('Expected integer');if(!fl&&(y===0n||(signed(t)&&x===-(1n<<BigInt(width(t)-1))&&y===-1n)))problem('Integer division error');z=name==='div'?x/y:x%y;break;
            case 'bitAnd':case 'bitOr':case 'bitXor':if(fl)problem('Expected integer');z=name==='bitAnd'?x&y:name==='bitOr'?x|y:x^y;break;default:problem('Unknown numeric method '+name);
        }return fl?V(t,z):integer(t,z);
    }
    function stringMethod(name,v,args,c){const s=v.data,a=n=>arity(args,n),arg=(i,t)=>ev(args[i],c,t);
        switch(name){
            case 'len':a(0);return int(s.length);
            case 'at':a(1);return int(s[index(arg(0,T('Int')),s.length)]);
            case 'slice':{a(2);const l=index(arg(0,T('Int')),s.length,true),r=index(arg(1,T('Int')),s.length,true);if(r<l)problem('Invalid slice');return str(s.slice(l,r));}
            case 'concat':{a(1);const b=arg(0,T('String')).data,out=new Uint8Array(s.length+b.length);out.set(s);out.set(b,s.length);return str(out);}
            case 'split':{a(1);const sep=arg(0,T('String')).data;if(!sep.length)problem('Empty delimiter');let start=0,xs=[];for(let i=0;i<=s.length-sep.length;){let match=true;for(let j=0;j<sep.length;j++)if(s[i+j]!==sep[j]){match=false;break;}if(match){xs.push(str(s.slice(start,i)));i+=sep.length;start=i;}else i++;}xs.push(str(s.slice(start)));return array(T('String'),xs);}
            case 'tokens':a(0);return array(T('String'),tokenizeString(s));
            case 'int':{a(0);const x=parseNumber(T('Int'),text(v));if(!x)problem('Invalid Int');return x;}
            case 'ints':a(0);return array(T('Int'),tokenizeString(s).map(x=>{const y=parseNumber(T('Int'),text(x));if(!y)problem('Invalid Int');return y;}));
            case 'parse':{a(1);const t=resolve(parseType(litStr(args[0])),c);if(!numtype(t))problem('Expected numeric type');return option(t,parseNumber(t,text(v)));}
            case 'bytes':a(0);return array(T('Int'),Array.from(s,int));
            case 'write':a(0);emit(text(v));return unit();
            case 'lt':case 'le':case 'gt':case 'ge':{a(1);const x=compare(v,arg(0,T('String')));return bool(name==='lt'?x<0:name==='le'?x<=0:name==='gt'?x>0:x>=0);}
        }problem('Unknown String method '+name);
    }
    function arrayMethod(name,v,args,c,want){const d=v.data,xs=d.items,t=v.type.args[0],a=n=>arity(args,n),arg=(i,t)=>ev(args[i],c,t);const grow=n=>{if(n>1000000)problem('Browser array limit exceeded');if(n>d.capacity)d.capacity=Math.min(1000000,Math.max(n,4,d.capacity*2));};
        switch(name){
            case 'len':a(0);return int(xs.length);
            case 'capacity':a(0);return int(d.capacity);
            case 'isEmpty':a(0);return bool(!xs.length);
            case 'at':a(1);return xs[index(arg(0,T('Int')),xs.length)];
            case 'get':{a(1);const i=arg(0,T('Int')).data;if(i<0)problem('Negative index');return option(t,i<BigInt(xs.length)?xs[Number(i)]:undefined);}
            case 'set':{a(2);const i=index(arg(0,T('Int')),xs.length),x=arg(1,t);xs[i]=x;return v;}
            case 'push':{a(1);const x=arg(0,t);collectionMutation(v);grow(xs.length+1);xs.push(x);return v;}
            case 'pop':a(0);collectionMutation(v);return option(t,xs.pop());
            case 'clear':a(0);collectionMutation(v);xs.length=0;return v;
            case 'reserve':{a(1);const len=size(arg(0,T('Int')));collectionMutation(v);grow(len);return v;}
            case 'swap':{a(2);const i=index(arg(0,T('Int')),xs.length),j=index(arg(1,T('Int')),xs.length);[xs[i],xs[j]]=[xs[j],xs[i]];return v;}
            case 'slice':{a(2);const l=index(arg(0,T('Int')),xs.length,true),r=index(arg(1,T('Int')),xs.length,true);if(r<l)problem('Invalid slice');return array(t,xs.slice(l,r));}
            case 'join':a(1);return str(xs.map(show).join(text(arg(0,T('String')))));
            case 'equalsContent':{a(1);const other=arg(0,v.type).data.items;return bool(xs.length===other.length&&xs.every((x,i)=>equal(x,other[i])));}
        }
        if(['map','filter','fold','forEach','any','all','find'].includes(name)){
            a(name==='fold'?2:1);let acc=name==='fold'?arg(0,want):undefined, f=arg(name==='fold'?1:0),newtype=want?.args[0],out=[];
            return withIter(v,arr=>{for(let i=0;i<arr.length;i++){tick();const x=arr[i],r=invoke(f,name==='fold'?[acc,x]:[x],name==='fold'?acc.type:['filter','any','all','find'].includes(name)?T('Bool'):name==='map'?newtype:undefined);
                    if(name==='fold')acc=r;
                    if(name==='map'){newtype??=r.type;out.push(r);}
                    if(name==='filter'&&r.data)out.push(x);
                    if(name==='any'&&r.data)return bool(true);
                    if(name==='all'&&!r.data)return bool(false);
                    if(name==='find'&&r.data)return option(t,x);
                }if(name==='map')return array(newtype||t,out);if(name==='filter')return array(t,out);if(name==='fold')return acc;if(name==='any')return bool(false);if(name==='all')return bool(true);if(name==='find')return option(t);return unit();});
        }problem('Unknown Array method '+name);
    }
    function math(name,args,c){const arg=(i,t)=>ev(args[i],c,t);
        if(name==='gcd'||name==='lcm'){arity(args,2);const leftLit=args[0].k==='int',rightLit=args[1].k==='int';let a,b;if(leftLit&&!rightLit){b=arg(1);a=arg(0,b.type);}else{a=arg(0);b=arg(1,a.type);}if(!['Int','UInt'].includes(a.type.name)||a.data<0n||b.data<0n)problem('Expected nonnegative integers');let x=a.data,y=b.data;while(y!==0n){[x,y]=[y,x%y];}return integer(a.type,name==='gcd'?x:x===0n?0n:a.data/x*b.data,true);}
        if(name==='powMod'){arity(args,3);let a=arg(0,T('UInt')).data,b=arg(1,T('UInt')).data,m=arg(2,T('UInt')).data;if(!m)problem('Zero modulus');let out=1n%m;for(a%=m;b;b>>=1n,a=a*a%m){if(b&1n)out=out*a%m;}return scalar('UInt',out);}
        arity(args,1);const x=arg(0,T('Float')).data;if(name==='isNaN')return bool(Number.isNaN(x));if(name==='isFinite')return bool(Number.isFinite(x));if(['sqrt','sin','cos','exp','log'].includes(name))return scalar('Float',Math[name](x));problem('Unknown math function '+name);
    }
    function collections(name,args,c){const custom=name.endsWith('By'),search=name==='lowerBound'||name==='upperBound';arity(args,custom||search?2:1);const v=expect(ev(args[0],c),'Array'),t=v.type.args[0],f=custom?ev(args[1],c):null,less=(a,b)=>{tick();return f?expect(invoke(f,[a,b]),'Bool').data:compare(a,b,true)<0;};
        if(search){const target=ev(args[1],c,t);let l=0,r=v.data.items.length;while(l<r){const mid=(l+r)>>1,at=v.data.items[mid];if(name==='lowerBound'?less(at,target):!less(target,at))l=mid+1;else r=mid;}return int(l);}
        if(!['sort','sortBy','sorted','sortedBy'].includes(name))problem('Unknown collections function '+name);
        return withIter(v,items=>{const out=items.slice().sort((a,b)=>less(a,b)?-1:less(b,a)?1:0);if(name.startsWith('sorted'))return array(t,out);v.data.items.splice(0,v.data.items.length,...out);return v;});
    }
    try{const main=register(parse(source),'');ev(main.entry,ctx(main));return {ok:true,output};}
    catch(e){return {ok:false,output,error:e.message||String(e)};}
}
