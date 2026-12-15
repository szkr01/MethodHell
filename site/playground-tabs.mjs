// Independent in-memory program drafts; the editor and runner use only the active draft.
export class ProgramTabs {
    tabs=[];
    active=null;
    nextId=0;
    untitled=0;
    snippet=0;
    add(name,source='',input='',exampleId=''){
        const tab={id:++this.nextId,name,exampleId,original:{source,input},source,input,view:null,result:null};
        this.tabs.splice(this.tabs.indexOf(this.active)+1,0,tab);
        return this.active=tab;
    }
    newProgram(){return this.add('untitled-'+(++this.untitled)+'.hell');}
    openCode(source,input=''){return this.add('example-'+(++this.snippet)+'.hell',source,input);}
    openExample(example){
        return this.active=this.tabs.find(t=>t.exampleId===example.id)||
            this.add(example.path.split('/').at(-1),example.source,example.input,example.id);
    }
    close(tab){
        const index=this.tabs.indexOf(tab);
        this.tabs.splice(index,1);
        if(tab===this.active)this.active=this.tabs[Math.min(index,this.tabs.length-1)]||this.newProgram();
        return this.active;
    }
    reset(){
        Object.assign(this.active,this.active.original,{view:null,result:null});
    }
}
