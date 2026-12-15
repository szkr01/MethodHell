import {complete} from './completion.mjs';
import {ProgramTabs} from './playground-tabs.mjs';
const $ = selector => document.querySelector(selector);
const main = $('#main'), sidebar = $('#sidebar');
let data, currentRoute = '', worker = null, timer = null, toastTimer = null;
const programs=new ProgramTabs();
const splitSizes = {horizontal:2/3, vertical:0.57, io:0.32};
const narrow = matchMedia('(max-width:680px)');
const github = 'https://github.com/szkr01/MethodHell';
const escape = value => String(value).replace(/[&<>"']/g, x => ({'&':'&amp;','<':'&lt;','>':'&gt;','"':'&quot;',"'":'&#39;'}[x]));
const attr = escape;
const searchDialog = $('#search-dialog'), searchInput = $('#search-input'), searchResults = $('#search-results');
const mobileButton = $('#mobile-menu'), mobileBackdrop = $('#mobile-backdrop');
function setTheme(theme) {
    document.documentElement.dataset.theme = theme;
    $('#theme-toggle').textContent = theme === 'dark' ? '☀' : '◐';
    $('#theme-toggle').title = theme === 'dark' ? 'ライトテーマ' : 'ダークテーマ';
    localStorage.setItem('mh-theme', theme);
}
setTheme(localStorage.getItem('mh-theme') || (matchMedia('(prefers-color-scheme: dark)').matches ? 'dark' : 'light'));
$('#theme-toggle').onclick = () => setTheme(document.documentElement.dataset.theme === 'dark' ? 'light' : 'dark');
function menu(open) { sidebar.classList.toggle('open',open);mobileBackdrop.classList.toggle('show',open);mobileButton.setAttribute('aria-expanded',String(open)); }
mobileButton.onclick = () => menu(!sidebar.classList.contains('open'));
mobileBackdrop.onclick = () => menu(false);
function toast(message){const node=$('#toast');node.textContent=message;node.style.display='block';clearTimeout(toastTimer);toastTimer=setTimeout(()=>node.style.display='none',1700);}
async function copy(value){try{await navigator.clipboard.writeText(value);toast('コピーしました');}catch{toast('コピーできませんでした');}}
function highlight(source){
    const pattern=/(\/\*[\s\S]*?\*\/|\/\/[^\n]*|"(?:\\[\s\S]|[^"\\])*"|-?\b\d+(?:\.\d+)?(?:[eE][+-]?\d+)?|\b(?:true|false|Hell)\b|\b[A-Za-z_][\w]*(?=\s*\())/g;
    let out='',start=0;for(const m of source.matchAll(pattern)){const p=m.index,s=m[0];out+=escape(source.slice(start,p));const kind=s.startsWith('//')||s.startsWith('/*')?'c':s.startsWith('"')?'s':/^-?\d/.test(s)?'n':['Hell','true','false'].includes(s)?'k':'m';out+='<span class="syntax-'+kind+'">'+escape(s)+'</span>';start=p+s.length;}return out+escape(source.slice(start));
}
function inline(markdown){
    let out='',start=0;
    const re=/(`[^`]*`|\*\*[^*]+\*\*|\[[^\]]+\]\([^\s)]+\))/g;
    for(const m of markdown.matchAll(re)){out+=escape(markdown.slice(start,m.index));const s=m[0];
        if(s.startsWith('`'))out+='<code>'+escape(s.slice(1,-1))+'</code>';
        else if(s.startsWith('**'))out+='<strong>'+escape(s.slice(2,-2))+'</strong>';
        else {const p=s.lastIndexOf(']('),title=s.slice(1,p),href=s.slice(p+2,-1);out+=/^https?:\/\//.test(href)?'<a href="'+attr(href)+'" target="_blank" rel="noopener">'+escape(title)+'</a>':escape(title);}
        start=m.index+s.length;
    }return out+escape(markdown.slice(start));
}
let codeBlocks=[];
function codeBox(code,lang='javascript',label='example.hell'){
    const i=codeBlocks.push(code)-1,tryButton=lang==='javascript'||lang==='hell';
    return '<div class="code-block"><div class="code-bar"><span>'+escape(label)+'</span><div class="code-tools"><button class="button compact" data-copy-code="'+i+'">コピー</button>'+(tryButton?'<button class="button compact action-link" data-try-code="'+i+'">▶ 試す</button>':'')+'</div></div><pre><code>'+(tryButton?highlight(code):escape(code))+'</code></pre></div>';
}
function markdown(md){
    const lines=md.split('\n'),toc=[],html=[];let i=0;
    const tableCells=l=>l.trim().replace(/^\||\|$/g,'').split('|').map(x=>x.trim());
    while(i<lines.length){
        const line=lines[i];
        if(!line.trim()){i++;continue;}
        if(line.startsWith('```')){const lang=line.slice(3).trim(),s=[];i++;while(i<lines.length&&!lines[i].startsWith('```'))s.push(lines[i++]);i++;html.push(codeBox(s.join('\n'),lang,lang==='javascript'?'example.hell':lang||'text'));continue;}
        const h=line.match(/^(#{2,5})\s+(.+)$/);
        if(h){const level=Math.min(h[1].length,4),id='part-'+toc.length,title=h[2];toc.push({id,title});html.push('<h'+level+' id="'+id+'">'+inline(title)+'</h'+level+'>');i++;continue;}
        if(line.startsWith('|')&&/^\s*\|?[\s:|\-]+\|?\s*$/.test(lines[i+1]||'')){const header=tableCells(line);i+=2;const body=[];while(i<lines.length&&lines[i].startsWith('|'))body.push(tableCells(lines[i++]));html.push('<div class="table-wrap"><table><thead><tr>'+header.map(c=>'<th>'+inline(c)+'</th>').join('')+'</tr></thead><tbody>'+body.map(row=>'<tr>'+row.map(c=>'<td>'+inline(c)+'</td>').join('')+'</tr>').join('')+'</tbody></table></div>');continue;}
        const list=line.match(/^(\s*)([-*]|\d+\.)\s+(.+)/);
        if(list){const type=/\d/.test(list[2])?'ol':'ul',items=[];while(i<lines.length){const m=lines[i].match(/^\s*([-*]|\d+\.)\s+(.+)/);if(!m||(/\d/.test(m[1])?'ol':'ul')!==type)break;items.push('<li>'+inline(m[2])+'</li>');i++;}html.push('<'+type+'>'+items.join('')+'</'+type+'>');continue;}
        if(/^---+$/.test(line)){html.push('<hr>');i++;continue;}
        const paragraph=[line];i++;while(i<lines.length&&lines[i].trim()&&!/^(?:#{2,5}\s|```|\||\s*[-*]\s+|\s*\d+\.\s+)/.test(lines[i]))paragraph.push(lines[i++]);html.push('<p>'+inline(paragraph.join(' '))+'</p>');
    }
    return {html:html.join(''),toc};
}
function navigation(){
    const groups=[['言語の基礎',1,5],['制御・メモリ・数値',6,8],['標準機能',9,10],['ユーザー定義とモジュール',11,12],['実行環境と実践',13,15]];
    $('#spec-nav').innerHTML=groups.map(([title,l,r])=>'<div class="nav-group"><div class="nav-title">'+title+'</div>'+data.sections.filter(x=>x.number>=l&&x.number<=r).map(x=>'<a href="#'+x.id+'" data-route="'+x.id+'" class="nav-link"><span class="nav-number">'+x.number+'</span><span>'+escape(x.title)+'</span></a>').join('')+'</div>').join('');
}
function docLayout(body,toc=[],route=currentRoute){
    const right=toc.length?'<aside class="toc"><div class="toc-title">この記事の内容</div>'+toc.map(t=>'<a href="#'+route+'~'+t.id+'">'+escape(t.title)+'</a>').join('')+'</aside>':'';
    main.innerHTML='<div class="reference-layout"><article>'+body+'</article>'+right+'</div>';
    main.querySelectorAll('[data-copy-code]').forEach(b=>b.onclick=()=>copy(codeBlocks[Number(b.dataset.copyCode)]));
    main.querySelectorAll('[data-try-code]').forEach(b=>b.onclick=()=>openCode(codeBlocks[Number(b.dataset.tryCode)]));
}
function quick(title,description,id){return '<a class="quick-link" href="#'+id+'"><span>'+escape(title)+'<small>'+escape(description)+'</small></span><span>→</span></a>';}
function overview(){
    const hello='Hell.stdin().ints().let(input =>\n    input.at(0).add(input.at(1)).print()\n)';
    const body='<div class="eyebrow">Language reference / v1.0</div><h1>Method Hell</h1><p class="lead">メソッドチェーンとラムダ式だけで処理を記述する静的型付け言語です。スコープ単位の領域（リージョン）でメモリを管理し、GC なしで x86-64 ネイティブバイナリへコンパイルできます。</p>'+
        '<div class="intro-actions"><a class="button primary" href="#playground">▶ Playground を開く</a><a class="button outline" href="#ref-1">リファレンスを読む</a><a class="button compact" href="'+github+'" target="_blank" rel="noopener">ソースコード ↗</a></div>'+
        '<h2 id="intro-first">最初のプログラム</h2><p>標準入力から整数を読み取り、先頭の 2 つを足して出力する例です。</p>'+codeBox(hello,'hell','sum.hell')+
        '<div class="table-wrap"><table><thead><tr><th>標準入力</th><th>標準出力</th></tr></thead><tbody><tr><td><code>10 20</code></td><td><code>30</code></td></tr></tbody></table></div>'+
        '<h2 id="intro-concepts">リファレンス</h2><div class="quick-group">'+quick('構文と変数束縛','リテラル、ラムダ式、let、分解パターン','ref-2')+quick('型とメモリ管理','静的型付け、ジェネリクス、領域と寿命、copy','ref-3')+quick('組み込み機能と標準モジュール','Array、String、Cell、Option、Result、math、collections','ref-9')+quick('ユーザー定義型とモジュール','Record、関数、メソッド、import / export','ref-11')+quick('コード集','実行可能なサンプルと競技プログラミングの実例','examples')+'</div>'+
        '<h2 id="intro-native">ネイティブコンパイラ</h2><p>C++20 で実装されたコンパイラが、C コードを経由して Linux ELF64 / Windows PE32+ の実行ファイルを生成します。</p>'+codeBox('make\nbuild/hellc run examples/hello.hell\nbuild/hellc build examples/abc478_e.hell --emit-c -o submission.c','sh','terminal')+'<p><a href="#ref-14">コンパイラと CLI の使い方 →</a></p>';
    docLayout(body,[{id:'intro-first',title:'最初のプログラム'},{id:'intro-concepts',title:'リファレンス'},{id:'intro-native',title:'ネイティブコンパイラ'}]);
    // A runnable snippet on the introduction should include its sample input.
    const tryBtn=main.querySelector('[data-try-code]');if(tryBtn)tryBtn.onclick=()=>openCode(hello,'10 20\n');
}
function showSpec(section){
    const result=markdown(section.markdown);
    const next=data.sections.find(x=>x.number===section.number+1),prev=data.sections.find(x=>x.number===section.number-1);
    let links='<div class="quick-group">';
    if(prev)links+=quick('← '+prev.title,'前の章',prev.id);
    if(next)links+=quick(next.title,'次の章',next.id);
    links+='</div>';
    const body='<div class="eyebrow">リファレンス / 第 '+section.number+' 章</div><h1>'+escape(section.title)+'</h1>'+result.html+links;
    docLayout(body,result.toc);
}
function showExamples(){
    const body='<div class="eyebrow">実行可能なサンプル</div><h1>コード集</h1><p class="lead">文法・型・標準 API の実例をそのまま Playground へ読み込んで試せます。エラー例には、コンパイル時や実行時にエラーとなるサンプルをまとめています。</p><div class="filter-box"><input id="example-filter" type="search" placeholder="例を検索…"></div><div id="example-list"></div>';
    docLayout(body,[{id:'samples-normal',title:'正常系'},{id:'samples-contest',title:'競技プログラミング'},{id:'samples-negative',title:'エラー例'}]);
    function render(query=''){
        const groups=[['samples-normal','正常系',x=>x.kind==='example'],['samples-contest','競技プログラミング',x=>x.kind==='contest'],['samples-negative','エラー例',x=>['compile','runtime'].includes(x.kind)]];
        $('#example-list').innerHTML=groups.map(([id,title,filter])=>{const xs=data.examples.filter(x=>filter(x)&&(x.title+' '+x.path+' '+x.description).toLowerCase().includes(query.toLowerCase()));if(!xs.length)return '';return '<h2 id="'+id+'">'+title+'</h2><div class="example-list">'+xs.map(x=>'<div class="example-row"><div class="example-meta"><strong>'+escape(x.title)+'</strong><small>'+escape(x.path.split('/').at(-1))+' · '+escape(x.description)+'</small></div><a class="button compact" href="'+github+'/blob/main/'+encodeURI(x.path)+'" target="_blank" rel="noopener">ソース ↗</a><button class="button compact outline" data-example="'+attr(x.id)+'">▶ 開く</button></div>').join('')+'</div>';}).join('')||'<p>一致する例がありません。</p>';
        $('#example-list').querySelectorAll('[data-example]').forEach(b=>b.onclick=()=>openExample(b.dataset.example));
    }
    $('#example-filter').oninput=e=>render(e.target.value);render();
}
function changeProgram(change){
    if(currentRoute==='playground')main._leavePlayground?.();
    change();
    if(currentRoute==='playground'){showPlayground();$('#source').focus({preventScroll:true});}
    else location.hash='playground';
}
function newProgram(){changeProgram(()=>programs.newProgram());}
function openCode(source,input=''){changeProgram(()=>programs.openCode(source,input));}
function openExample(id){
    if(programs.active?.exampleId===id&&currentRoute==='playground')return;
    const e=data.examples.find(x=>x.id===id);
    if(e)changeProgram(()=>programs.openExample(e));
}
function stopWorker(){if(worker){worker.terminate();worker=null;}clearTimeout(timer);timer=null;}
function bindSplitter(handle, container, kind) {
    const axis=()=>kind==='io'||narrow.matches?'vertical':'horizontal';
    const key=()=>kind==='io'?'io':axis();
    function update(value=splitSizes[key()]) {
        value=Math.min(.85,Math.max(.15,value));splitSizes[key()]=value;
        container.style.setProperty('--split-first',value+'fr');
        container.style.setProperty('--split-second',(1-value)+'fr');
        handle.setAttribute('aria-orientation',axis()==='horizontal'?'vertical':'horizontal');
        handle.setAttribute('aria-valuenow',Math.round(value*100));main._positionCompletion?.();
    }
    handle.onpointerdown=e=>{
        if(e.button!==0)return;
        e.preventDefault();handle.setPointerCapture(e.pointerId);handle.classList.add('dragging');
    };
    handle.onpointermove=e=>{
        if(!handle.hasPointerCapture(e.pointerId))return;
        const r=container.getBoundingClientRect(),horizontal=axis()==='horizontal';
        update(horizontal?(e.clientX-r.left)/r.width:(e.clientY-r.top)/r.height);
    };
    handle.onlostpointercapture=()=>handle.classList.remove('dragging');
    handle.onkeydown=e=>{
        const direction=axis()==='horizontal'?['ArrowLeft','ArrowRight']:['ArrowUp','ArrowDown'];
        if(!direction.includes(e.key)&&!['Home','End'].includes(e.key))return;
        e.preventDefault();update(e.key==='Home'?.15:e.key==='End'?.85:splitSizes[key()]+(e.key===direction[0]?-.03:.03));
    };
    update();
    return update;
}
function showPlayground(){
    if(!programs.active)programs.openExample(data.examples.find(x=>x.id==='12_io'));
    const draft=programs.active;main._positionCompletion=null;
    const options=[['言語の実例',x=>x.kind==='example'],['競技プログラミング',x=>x.kind==='contest'],['実行時エラー例',x=>x.kind==='runtime'],['静的エラー例（ネイティブで検証）',x=>x.kind==='compile']].map(([name,f])=>'<optgroup label="'+name+'">'+data.examples.filter(f).map(x=>'<option value="'+attr(x.id)+'">'+escape(x.title)+'</option>').join('')+'</optgroup>').join('');
    main.innerHTML='<section class="playground" aria-label="Playground">'+
        '<div class="playground-toolbar"><select id="example-select" aria-label="サンプルを選択"><option value="">サンプルを開く</option>'+options+'</select><button id="run" class="button primary">▶ 実行 <span class="shortcut">Ctrl Enter</span></button><button id="stop" class="button outline" disabled>■ 停止</button><div class="toolbar-spacer"></div><button class="button compact outline" id="reset">リセット</button><button class="button compact outline" id="copy-source">コピー</button><button class="button compact outline" id="download">.hell を保存</button></div>'+
        '<div class="workbench"><div class="editor-pane"><div class="editor-tabbar"><div id="editor-tabs" class="editor-tabs" role="tablist" aria-label="プログラム"></div><button id="new-program" class="tab-new" aria-label="新規プログラム" title="新規プログラム (Ctrl+N / Ctrl+Alt+N)">+</button></div><div class="editor"><pre class="gutter" id="line-numbers" aria-hidden="true"><span></span></pre><div class="code-stack"><pre id="highlight" aria-hidden="true"><span></span></pre><textarea id="source" aria-label="Method Hell ソースコード" aria-autocomplete="both" aria-controls="completion-list" autocapitalize="off" autocomplete="off" spellcheck="false" wrap="off"></textarea></div></div><div class="panel-footer"><span id="code-size"></span><span>UTF-8 · LF</span></div></div>'+
        '<div id="workspace-split" class="resize-handle" role="separator" tabindex="0" aria-label="エディタと入出力の境界" aria-valuemin="15" aria-valuemax="85"></div><div class="console-pane"><div class="pane-head"><strong>入出力</strong><span id="status" class="status"><span class="status-dot"></span><span>待機中</span></span></div><div class="console-body"><div class="stdin-section"><div class="console-label"><span>標準入力</span><button id="clear-input" class="button compact">クリア</button></div><textarea id="stdin" aria-label="標準入力" spellcheck="false" placeholder="入力データを記述…"></textarea></div><div id="io-split" class="resize-handle" role="separator" tabindex="0" aria-label="標準入力と標準出力の境界" aria-valuemin="15" aria-valuemax="85"></div><div class="console-output"><div class="console-label"><span>標準出力 / エラー</span><button id="copy-output" class="button compact">コピー</button></div><pre id="output" class="empty" aria-live="polite">実行すると結果が表示されます。</pre></div></div><div class="panel-footer"><span id="elapsed">—</span><span>ブラウザ実行系</span></div></div></div><div id="completion-popup" hidden><div id="completion-list" role="listbox" aria-label="補完候補"></div><div class="completion-keys"><span>↑ ↓ 選択</span><span>Tab / Enter 確定</span><span>Esc 閉じる</span></div></div></section>';
    const source=$('#source'),input=$('#stdin'),numbers=$('#line-numbers>span'),pre=$('#highlight>span'),output=$('#output'),runBtn=$('#run'),stopBtn=$('#stop'),status=$('#status');source.value=draft.source;input.value=draft.input;
    const tabList=$('#editor-tabs');
    function renderTabs(){
        tabList.innerHTML=programs.tabs.map(t=>'<div class="editor-tab'+(t===programs.active?' active':'')+'"><button class="tab-name" role="tab" aria-selected="'+(t===programs.active)+'" data-open-tab="'+t.id+'" title="'+attr(t.name)+'">'+escape(t.name)+'</button><button class="tab-close" data-close-tab="'+t.id+'" aria-label="'+attr(t.name+' を閉じる')+'" title="閉じる">×</button></div>').join('');
        tabList.querySelector('.editor-tab.active')?.scrollIntoView({block:'nearest',inline:'nearest'});
    }
    tabList.onclick=e=>{
        const close=e.target.closest('[data-close-tab]'),open=e.target.closest('[data-open-tab]');
        if(close){
            const tab=programs.tabs.find(t=>t.id===Number(close.dataset.closeTab));
            if(tab===programs.active)changeProgram(()=>programs.close(tab));
            else{programs.close(tab);renderTabs();}
        }else if(open){
            const tab=programs.tabs.find(t=>t.id===Number(open.dataset.openTab));
            if(tab!==programs.active)changeProgram(()=>programs.active=tab);
        }
    };
    $('#new-program').onclick=newProgram;renderTabs();
    main._resizePlayground=bindSplitter($('#workspace-split'),$('.workbench'),'workspace');bindSplitter($('#io-split'),$('.console-body'),'io');
    const popup=$('#completion-popup'),list=$('#completion-list');
    let suggestions=[],choice=0,composing=false,dismissed=null,lastPosition=-1;
    function placePopup(){
        const ghost=pre.querySelector('.completion-ghost');
        if(!ghost){popup.hidden=true;return;}
        const caret=ghost.getBoundingClientRect(),bounds=source.getBoundingClientRect();
        if(caret.left<bounds.left||caret.left>=bounds.left+source.clientWidth||caret.bottom<bounds.top||caret.top>=bounds.top+source.clientHeight){popup.hidden=true;return;}
        const prefix=/[A-Za-z_]\w*$/.exec(source.value.slice(0,source.selectionStart))?.[0]||'';
        const previous=ghost.previousSibling, text=previous?.nodeType===1?previous.lastChild:previous;
        let anchor=caret.left;
        if(prefix&&text?.nodeType===3&&text.textContent.endsWith(prefix)){
            const range=document.createRange();range.setStart(text,text.length-prefix.length);range.setEnd(text,text.length);anchor=range.getBoundingClientRect().left;
        }
        popup.hidden=false;
        const below=innerHeight-caret.bottom-8,above=caret.top-8;
        const maxHeight=Math.max(64,Math.min(264,Math.max(below,above)));
        popup.style.maxHeight=maxHeight+'px';
        const width=popup.offsetWidth,height=popup.offsetHeight;
        popup.style.left=Math.max(8,Math.min(Math.max(bounds.left,anchor),innerWidth-width-8))+'px';
        popup.style.top=(below>=height||below>=above?caret.bottom+3:caret.top-height-3)+'px';
    }
    main._positionCompletion=placePopup;
    function syncScroll(){pre.style.transform='translate('+(-source.scrollLeft)+'px,'+(-source.scrollTop)+'px)';numbers.style.transform='translateY('+(-source.scrollTop)+'px)';placePopup();}
    function render() {
        const c=suggestions[choice],pos=source.selectionStart;
        pre.innerHTML=(c?highlight(source.value.slice(0,pos))+'<span class="completion-ghost">'+escape(c.suffix)+'</span>'+highlight(source.value.slice(pos)):highlight(source.value))+'\n';
        if(c){
            const previousScroll=list.scrollTop;
            list.innerHTML=suggestions.map((item,index)=>'<div id="completion-option-'+index+'" role="option" aria-selected="'+(index===choice)+'" data-completion="'+index+'" class="completion-option"><span class="completion-symbol">'+(item.kind==='method'?'ƒ':'·')+'</span><span class="completion-name">'+escape(item.name)+'</span>'+(item.kind==='method'?'<span class="completion-signature">'+(item.arity?'(…)':'()')+'</span>':'')+'</div>').join('');
            popup.hidden=false;list.scrollTop=previousScroll;
            source.setAttribute('aria-activedescendant','completion-option-'+choice);
        }else{
            popup.hidden=true;list.innerHTML='';source.removeAttribute('aria-activedescendant');
        }
        syncScroll();
        if(c&&!popup.hidden){
            const row=list.children[choice];
            if(row.offsetTop<list.scrollTop)list.scrollTop=row.offsetTop;
            else if(row.offsetTop+row.offsetHeight>list.scrollTop+list.clientHeight)list.scrollTop=row.offsetTop+row.offsetHeight-list.clientHeight;
        }
    }
    function updateCompletion(force=false) {
        const pos=source.selectionStart, moved=pos!==lastPosition;
        if(moved){dismissed=null;lastPosition=pos;choice=0;}
        const old=suggestions[choice]?.suffix;
        suggestions=document.activeElement===source&&!composing&&source.selectionEnd===pos&&dismissed!==pos?complete(source.value,pos,data.libraries):[];
        if(choice>=suggestions.length)choice=0;
        if(force||moved||old!==suggestions[choice]?.suffix)render();
    }
    function sync(){draft.source=source.value;const lines=source.value.split('\n').length;numbers.textContent=Array.from({length:lines},(_,i)=>i+1).join('\n')+'\n';$('#code-size').textContent=lines+' 行 · '+new TextEncoder().encode(source.value).length+' bytes';dismissed=null;choice=0;updateCompletion(true);}
    function acceptCompletion(){
        const c=suggestions[choice];if(!c)return false;
        const pos=source.selectionStart;source.setRangeText(c.suffix,pos,pos,'end');source.setSelectionRange(pos+c.suffix.length-c.back,pos+c.suffix.length-c.back);source.focus();sync();return true;
    }
    source.oninput=sync;source.onscroll=syncScroll;input.oninput=()=>draft.input=input.value;
    source.onselectionchange=()=>updateCompletion();
    source.onkeyup=()=>updateCompletion();
    source.onfocus=()=>updateCompletion();
    source.onblur=()=>updateCompletion();
    source.onpointerdown=()=>{if(suggestions.length){suggestions=[];render();}};
    source.oncompositionstart=()=>{composing=true;updateCompletion();};
    source.oncompositionend=()=>{composing=false;sync();};
    list.onpointerdown=e=>{if(e.target.closest('[data-completion]'))e.preventDefault();};
    list.onclick=e=>{const row=e.target.closest('[data-completion]');if(row){choice=Number(row.dataset.completion);acceptCompletion();}};
    if(draft.view){source.setSelectionRange(draft.view.start,draft.view.end,draft.view.direction);source.scrollTop=draft.view.top;source.scrollLeft=draft.view.left;input.scrollTop=draft.view.inputTop;}
    sync();
    function state(kind,label){status.className='status '+kind;status.querySelector('span:last-child').textContent=label;}
    function renderResult(){
        const r=draft.result;if(!r)return;
        state(r.kind,r.label);output.className=r.kind==='error'?'failed':'';
        output.textContent=r.value||'（出力なし）';$('#elapsed').textContent=r.elapsed===undefined?'—':r.elapsed.toFixed(1)+' ms · ブラウザ';
    }
    renderResult();
    function done(kind,label,value,elapsed){stopWorker();draft.result={kind,label,value,elapsed};runBtn.disabled=false;stopBtn.disabled=true;renderResult();}
    function execute(){stopWorker();draft.source=source.value;draft.input=input.value;runBtn.disabled=true;stopBtn.disabled=false;state('running','実行中');output.className='empty';output.textContent='実行しています…';$('#elapsed').textContent='—';
        worker=new Worker(new URL('./worker.mjs',import.meta.url),{type:'module'});
        worker.onmessage=({data:r})=>done(r.ok?'success':'error',r.ok?'正常終了':'エラー',r.output+(r.ok?'':(r.output?'\n':'')+r.error),r.elapsed);
        worker.onerror=e=>done('error','エラー',e.message||'ブラウザ実行系の起動に失敗しました');
        worker.postMessage({source:draft.source,input:draft.input,libraries:data.libraries});
        timer=setTimeout(()=>done('error','時間制限','ブラウザの実行時間制限 (10 秒) に達しました。'),10000);
    }
    runBtn.onclick=execute;stopBtn.onclick=()=>done('error','停止しました','実行を停止しました。');
    $('#example-select').onchange=e=>{const id=e.target.value;e.target.value='';if(id)openExample(id);};
    $('#reset').onclick=()=>{stopWorker();programs.reset();showPlayground();};
    $('#copy-source').onclick=()=>copy(source.value);$('#copy-output').onclick=()=>copy(output.textContent);
    $('#clear-input').onclick=()=>{input.value='';draft.input='';};
    $('#download').onclick=()=>{const url=URL.createObjectURL(new Blob([source.value],{type:'text/plain;charset=utf-8'}));const a=document.createElement('a');a.href=url;a.download=draft.name;a.click();setTimeout(()=>URL.revokeObjectURL(url),1000);};
    source.onkeydown=e=>{
        if(e.isComposing||composing)return;
        if(e.key==='Escape'&&suggestions.length){e.preventDefault();dismissed=source.selectionStart;suggestions=[];render();return;}
        if(['ArrowUp','ArrowDown'].includes(e.key)&&!e.shiftKey&&!e.ctrlKey&&!e.metaKey&&suggestions.length){e.preventDefault();choice=(choice+(e.key==='ArrowDown'?1:-1)+suggestions.length)%suggestions.length;render();return;}
        if(e.key==='Enter'&&!e.ctrlKey&&!e.metaKey&&!e.shiftKey&&suggestions.length){e.preventDefault();acceptCompletion();return;}
        if(e.key==='Tab'&&!e.shiftKey){e.preventDefault();if(!acceptCompletion()){source.setRangeText('    ',source.selectionStart,source.selectionEnd,'end');sync();}}
    };
    main._execute=execute;
    main._leavePlayground=()=>{
        if(worker)done('error','停止しました','実行を停止しました。');
        draft.view={start:source.selectionStart,end:source.selectionEnd,direction:source.selectionDirection,top:source.scrollTop,left:source.scrollLeft,inputTop:input.scrollTop};
    };
}
function route(){
    if(!data)return;
    const [id,anchor]=location.hash.slice(1).split('~');const next=id||'overview';
    if(next!==currentRoute||!anchor){
        if(currentRoute==='playground')main._leavePlayground?.();
        currentRoute=next;codeBlocks=[];main._execute=null;main._resizePlayground=null;main._positionCompletion=null;main._leavePlayground=null;main.classList.toggle('playground-view',next==='playground');
        if(next==='overview')overview();
        else if(next==='playground')showPlayground();
        else if(next==='examples')showExamples();
        else{const s=data.sections.find(x=>x.id===next);if(s)showSpec(s);else{location.hash='overview';return;}}
        $('#breadcrumb').textContent=next==='overview'?'Reference / はじめに':next==='playground'?'Playground':next==='examples'?'Reference / コード集':'Reference / '+data.sections.find(x=>x.id===next).title;
        document.title=$('#breadcrumb').textContent+' — Method Hell';
        document.querySelectorAll('[data-route]').forEach(a=>{a.classList.toggle('active',a.dataset.route===next);if(a.dataset.route===next)a.setAttribute('aria-current','page');else a.removeAttribute('aria-current');});
        main.scrollTop=0;
    }
    if(anchor)requestAnimationFrame(()=>document.getElementById(anchor)?.scrollIntoView({block:'start'}));
    menu(false);
}
function showSearch(){
    if(!data)return;searchDialog.showModal();searchInput.value='';results('');searchInput.focus();
}
function results(q){
    q=q.toLowerCase().trim();let items=[];
    if(!q){items=[{title:'Playground',detail:'ブラウザ上でコードを実行する',id:'playground'},{title:'コード集',detail:'実行可能な Method Hell のサンプル一覧',id:'examples'},{title:'リファレンス',detail:'字句と構文から読み始める',id:'ref-2'}];}
    else {
        for(const s of data.sections){const body=s.markdown,low=body.toLowerCase(),j=low.indexOf(q);if(s.title.toLowerCase().includes(q)||j>=0){const detail=j>=0?body.slice(Math.max(0,j-35),j+90).replace(/\s+/g,' '):'リファレンス';items.push({title:s.number+'. '+s.title,detail,id:s.id,rank:s.title.toLowerCase().includes(q)?0:1});}}
        for(const e of data.examples)if((e.title+' '+e.description+' '+e.source).toLowerCase().includes(q))items.push({title:e.title,detail:e.path,example:e.id,rank:e.title.toLowerCase().includes(q)?0:2});
        items.sort((a,b)=>a.rank-b.rank);
    }
    searchResults.innerHTML=items.length?items.slice(0,18).map((s,i)=>'<button class="search-result" data-result="'+i+'"><strong>'+escape(s.title)+'</strong><small>'+escape(s.detail)+'</small></button>').join(''):'<div class="loading">一致する結果がありません。</div>';
    searchResults.querySelectorAll('[data-result]').forEach(b=>b.onclick=()=>{const s=items[Number(b.dataset.result)];searchDialog.close();if(s.example)openExample(s.example);else location.hash=s.id;});
}
$('#search-open').onclick=showSearch;$('#search-close').onclick=()=>searchDialog.close();searchInput.oninput=()=>results(searchInput.value);
searchInput.onkeydown=e=>{if(e.key==='Enter'){e.preventDefault();searchResults.querySelector('button')?.click();}};
searchDialog.onclick=e=>{if(e.target===searchDialog)searchDialog.close();};
document.addEventListener('keydown',e=>{
    if(!(e.ctrlKey||e.metaKey))return;
    if(e.key.toLowerCase()==='k'){e.preventDefault();if(searchDialog.open)searchDialog.close();else showSearch();}
    if(currentRoute==='playground'&&!searchDialog.open){
        if(e.key.toLowerCase()==='n'&&!e.shiftKey){e.preventDefault();if(!e.repeat)newProgram();}
        if(e.key==='Enter'){e.preventDefault();main._execute?.();}
    }
});
narrow.addEventListener('change',()=>main._resizePlayground?.());
window.addEventListener('resize',()=>main._positionCompletion?.());
window.addEventListener('hashchange',route);
try {const response=await fetch('./content.json');if(!response.ok)throw Error('HTTP '+response.status);data=await response.json();navigation();route();}
catch(e){main.innerHTML='<div class="loading">リファレンスの読み込みに失敗しました。'+escape(e.message)+'</div>';}
