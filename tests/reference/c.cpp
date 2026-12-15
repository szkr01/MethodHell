#include <algorithm>
#include <iostream>
#include <vector>
int main(){std::ios::sync_with_stdio(false);std::cin.tie(nullptr);
    int n,k;std::cin>>n>>k;std::vector<long long>a(n);for(auto&x:a)std::cin>>x;auto b=a;std::stable_sort(b.begin(),b.end());int lo=n,hi=0;
    for(int i=0;i<n;i++)if(a[i]!=b[i]){lo=std::min(lo,i);hi=i+1;}
    std::cout<<(hi-lo<=k?"Yes":"No")<<'\n';
}
