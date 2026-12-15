#include <iostream>
#include <vector>
int main(){std::ios::sync_with_stdio(false);std::cin.tie(nullptr);
    int n,q;std::cin>>n>>q;
    using V=std::vector<long long>;V h(n+1,-1),rh(n+1,-1),to(q),rt(q),nx(q),rn(q),t(q),u(q),v(q),seen(n+1),order,stack,comp(n+1,-1);
    for(int i=0;i<q;i++){std::cin>>t[i]>>u[i]>>v[i];nx[i]=h[u[i]];h[u[i]]=i;to[i]=v[i];rn[i]=rh[v[i]];rh[v[i]]=i;rt[i]=u[i];}
    V cursor=h;
    for(int i=1;i<=n;i++)if(!seen[i]){seen[i]=1;stack.push_back(i);while(!stack.empty()){auto x=stack.back(),e=cursor[x];if(e==-1){stack.pop_back();order.push_back(x);}else{cursor[x]=nx[e];auto y=to[e];if(!seen[y]){seen[y]=1;stack.push_back(y);}}}}
    int id=0;for(int j=n-1;j>=0;j--){auto x=order[j];if(comp[x]!=-1)continue;comp[x]=id;stack.push_back(x);while(!stack.empty()){x=stack.back();stack.pop_back();for(auto e=rh[x];e!=-1;e=rn[e]){auto y=rt[e];if(comp[y]==-1){comp[y]=id;stack.push_back(y);}}}id++;}
    for(int i=0;i<q;i++)if(t[i]&&comp[u[i]]==comp[v[i]]){std::cout<<"No\n";return 0;}
    std::cout<<"Yes\n";for(int i=1;i<=n;i++)std::cout<<comp[i]+1<<(i==n?'\n':' ');
}
