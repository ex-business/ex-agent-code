#include "snippet.h"
#include <algorithm>
namespace exagent::lsp {
Snippet snippet(const QString &source){
 Snippet result;
 if(source.size()>65536){result.error=QStringLiteral("补全模板过长。");return result;}
 for(int i=0;i<source.size();){
  const auto ch=source[i++];
  if(ch=='\\' && i<source.size() && (source[i]=='$' || source[i]=='\\' || source[i]=='}')){result.text+=source[i++];continue;}
  if(ch!='$'){result.text+=ch;continue;}
  bool braces=i<source.size() && source[i]=='{';if(braces)++i;
  const int begin=i;while(i<source.size() && source[i].isDigit())++i;
  if(i==begin){result.error=QStringLiteral("此补全模板包含暂不支持的变量或变换。");return result;}
  bool valid=false;const int index=source.mid(begin,i-begin).toInt(&valid);
  if(!valid || index>1000){result.error=QStringLiteral("补全占位符编号无效。");return result;}
  const int start=result.text.size();
  if(braces){
   if(i<source.size() && source[i]==':'){
    ++i;bool closed=false;
    while(i<source.size()){
     auto c=source[i++];if(c=='}'){closed=true;break;}
     if(c=='\\' && i<source.size() && (source[i]=='$' || source[i]=='\\' || source[i]=='}'))c=source[i++];
     else if(c=='$' || c=='{'){result.error=QStringLiteral("此补全模板包含嵌套占位符。");return result;}
     result.text+=c;
    }
    if(!closed){result.error=QStringLiteral("补全占位符未闭合。");return result;}
   }else if(i<source.size() && source[i]=='}')++i;
   else{result.error=QStringLiteral("此补全模板格式暂不支持。");return result;}
  }
  for(const auto &stop:result.stops)if(stop.index==index){result.error=QStringLiteral("此补全模板包含镜像占位符，未插入。");return result;}
  result.stops.append({index,start,int(result.text.size())});
 }
 std::stable_sort(result.stops.begin(),result.stops.end(),[](auto a,auto b){return (a.index==0?1001:a.index)<(b.index==0?1001:b.index);});
 return result;
}
}
