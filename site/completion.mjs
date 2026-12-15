// Tolerant completion for unfinished source, independent of native compilation.
const methods = {
    Hell: 'stdin value/1 let/1 values/1 unit array/2 empty/1 generate/2 range/2 cell/1 some/1 none/1 ok/2 err/2 while/2 import/1 local module new/1 panic/1',
    Module: 'function/4 record/2 method/5 recursiveFunction/4 recursiveMethod/5 export/1 run/1',
    Common: 'print let/1 eq/1 ne/1 copy toString stdout while/2',
    Int: 'add/1 sub/1 mul/1 div/1 mod/1 neg abs lt/1 le/1 gt/1 ge/1 min/1 max/1 bitAnd/1 bitOr/1 bitXor/1 bitNot shl/1 shr/1 as/1 to/1',
    Float: 'add/1 sub/1 mul/1 div/1 neg abs lt/1 le/1 gt/1 ge/1 min/1 max/1 as/1',
    Bool: 'not and/1 or/1 xor/1 andThen/1 orElse/1 ifElse/2 then/1 select/2',
    String: 'len at/1 slice/2 concat/1 split/1 tokens int ints parse/1 bytes lt/1 le/1 gt/1 ge/1 write',
    Array: 'map/1 filter/1 forEach/1 fold/2 any/1 all/1 len capacity isEmpty at/1 get/1 set/2 push/1 pop clear reserve/1 swap/2 slice/2 find/1 join/1 equalsContent/1',
    Tuple: 'at/1 len',
    Cell: 'get set/1',
    Record: 'with/2',
    Option: 'isSome isNone unwrap unwrapOr/1 match/2 map/1',
    Result: 'isOk isErr unwrap unwrapErr match/2 map/1',
    Function: 'call/1 recursive/2 let/1',
    math: 'gcd/2 lcm/2 powMod/3 sqrt/1 sin/1 cos/1 exp/1 log/1 isNaN/1 isFinite/1',
    collections: 'sort/1 sortBy/2 sorted/1 sortedBy/2 lowerBound/2 upperBound/2',
};
const entries = text => (text || '').split(' ').filter(Boolean).map(s => {const [name,arity='0']=s.split('/');return {name,arity:Number(arity)};});
const allValueMethods = ['Common','Array','Int','Float','Bool','String','Cell','Tuple','Record','Option','Result','Function'].flatMap(t=>entries(methods[t]));
const tokensOf = source => Array.from(source.matchAll(/\/\/[^\n]*|\/\*[\s\S]*?(?:\*\/|$)|"(?:\\[\s\S]|[^"\\])*(?:"|$)|-?\d+(?:\.\d+)?(?:[eE][+-]?\d+)?|[A-Za-z_]\w*|=>|[^\s]/g),m=>m[0]);
const comment = s => s.startsWith('//')||s.startsWith('/*');
const unclosed = s => s?.startsWith('//') || (s?.startsWith('/*') && !s.endsWith('*/')) || (s?.startsWith('"') && !/^"(?:\\[\s\S]|[^"\\])*"$/.test(s));
const quoted = s => /^"[^"\\]*"$/.test(s||'') ? s.slice(1,-1) : '';
function startOf(tokens,end,open,close) {
    let depth=1;
    for(let i=end-1;i>=0;i--){if(tokens[i]===close)depth++;else if(tokens[i]===open&&!--depth)return i;}
    return -1;
}
function declared(source,type,exportedOnly=false) {
    const tokens=tokensOf(source).filter(x=>!comment(x)), result=[], exported=new Set();
    for(let i=0;i<tokens.length-3;i++) {
        if(tokens[i]!=='.'||tokens[i+2]!=='(')continue;
        const kind=tokens[i+1],first=quoted(tokens[i+3]);
        if(kind==='export')exported.add(first);
        if(type==='Local'&&['function','recursiveFunction'].includes(kind)&&first)result.push({name:first,arity:tokens[i+6]===']'?0:1});
        if(type.startsWith('Record:')&&first.split('<')[0]===type.slice(7)) {
            if(['method','recursiveMethod'].includes(kind)) {
                const name=quoted(tokens[i+5]);if(name)result.push({name,arity:tokens[i+8]===']'?0:1});
            } else if(kind==='record'&&tokens[i+5]==='[') {
                for(let j=i+6;tokens[j]==='[';){
                    const name=quoted(tokens[j+1]);if(name)result.push({name,arity:0});
                    j+=5;if(tokens[j]===',')j++;else break;
                }
            }
        }
    }
    return exportedOnly?result.filter(c=>exported.has(c.name)):result;
}
function typeAt(t,i,depth=0) {
    if(i<0||depth>32)return '';
    const x=t[i], recur=j=>typeAt(t,j,depth+1);
    if(x==='Hell')return 'Hell';
    if(x==='true'||x==='false')return 'Bool';
    if(x?.startsWith('"'))return 'String';
    if(/^-?\d/.test(x||''))return /[.eE]/.test(x)?'Float':'Int';
    if(x===']')return 'Array';
    if(x===')') {
        const j=startOf(t,i,'(',')'),method=t[j-1];
        if(j<0||t[j-2]!=='.')return '';
        const receiver=recur(j-3);
        if(receiver==='Hell') {
            if(method==='import')return quoted(t[j+1]);
            if(method==='new')return 'Record:'+quoted(t[j+1]).split('<')[0];
            if(method==='value')return recur(i-1);
            return ({stdin:'String',values:'Tuple',range:'Array',array:'Array',generate:'Array',empty:'Array',cell:'Cell',some:'Option',none:'Option',ok:'Result',err:'Result',module:'Module',local:'Local'})[method]||'';
        }
        if(receiver==='Module')return method==='run'?'':'Module';
        if(receiver==='collections')return method.endsWith('Bound')?'Int':'Array';
        if(receiver==='math')return ['isNaN','isFinite'].includes(method)?'Bool':['gcd','lcm','powMod'].includes(method)?'Int':'Float';
        if(['eq','ne','lt','le','gt','ge','any','all','isEmpty','isSome','isNone','isOk','isErr','equalsContent','not','and','or','xor','andThen','orElse'].includes(method))return 'Bool';
        if(['len','capacity','int'].includes(method))return 'Int';
        if(['toString','join','concat'].includes(method))return 'String';
        if(['ints','bytes','tokens','split','to','filter'].includes(method))return 'Array';
        if(['parse','find','pop'].includes(method))return 'Option';
        if(['copy','push','clear','reserve','swap','set','slice','add','sub','mul','div','mod','neg','abs','min','max','bitAnd','bitOr','bitXor','bitNot','shl','shr'].includes(method))return receiver;
        if(method==='map')return ['Array','Option','Result'].includes(receiver)?receiver:'';
        if(method==='as')return quoted(t[j+1])==='Float'?'Float':'Int';
        if(method==='recursive')return 'Function';
        return '';
    }
    // Recover a common single-parameter .let binding without requiring complete code.
    if(/^[A-Za-z_]\w*$/.test(x||''))for(let j=i-1;j>=4;j--){
        if(t[j]===x&&t[j+1]==='=>'&&t[j-1]==='('&&t[j-2]==='let'&&t[j-3]==='.')return recur(j-4);
    }
    return '';
}
export function complete(source,cursor,libraries={}) {
    const before=source.slice(0,cursor),after=source.slice(cursor);
    const raw=tokensOf(before);
    if(unclosed(raw.at(-1))||/^\w/.test(after))return [];
    const t=raw.filter(x=>!comment(x));
    const prefix=/[A-Za-z_]\w*$/.exec(before)?.[0]||'';
    if(prefix)t.pop();
    const member=t.at(-1)==='.';
    let candidates=[];
    if(member) {
        const receiver=typeAt(t,t.length-2);
        if(receiver==='Local')candidates=declared(source,'Local');
        else if(typeof libraries[receiver]==='string')candidates=declared(libraries[receiver],'Local',true);
        else if(receiver.startsWith('Record:')){
            const name=receiver.slice(7),dot=name.lastIndexOf('.');
            const recordSource=dot>=0?libraries[name.slice(0,dot)]||'':source;
            candidates=[...declared(recordSource,'Record:'+name.slice(dot+1)),...entries(methods.Record),...entries(methods.Common)];
        }
        else if(['Hell','Module','math','collections','Function'].includes(receiver))candidates=entries(methods[receiver]);
        else if(typeof methods[receiver]==='string')candidates=[...entries(methods[receiver]),...entries(methods.Common)];
        else candidates=[...allValueMethods,...Array.from(source.matchAll(/\.(?:recursiveMethod|method)\s*\(\s*"[^"]+"\s*,\s*"([A-Za-z_]\w*)"/g),m=>({name:m[1],arity:1}))];
    } else if(prefix) {
        const names=['Hell','true','false'];
        for(let i=0;i<t.length-1;i++)if(t[i+1]==='=>'){
            if(/^[A-Za-z_]\w*$/.test(t[i]))names.push(t[i]);
            else if(t[i]===')') {
                const j=startOf(t,i,'(',')');
                if(j>=0)names.push(...t.slice(j+1,i).filter(x=>/^[A-Za-z_]\w*$/.test(x)));
            }
        }
        return [...new Set(names)].filter(n=>n.startsWith(prefix)&&n!==prefix).map(name=>({name,suffix:name.slice(prefix.length),back:0,kind:'symbol'}));
    } else return [];
    const hasParen=/^\s*\(/.test(after), seen=new Set();
    return candidates.filter(c=>c.name.startsWith(prefix)&&!seen.has(c.name)&&seen.add(c.name)).map(c=>({
        name:c.name,kind:'method',arity:c.arity,
        suffix:c.name.slice(prefix.length)+(hasParen?'':'()'),
        back:hasParen||!c.arity?0:1,
    })).filter(c=>c.suffix);
}
