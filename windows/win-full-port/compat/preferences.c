#include "preferences.h"
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
/* Deliberately small grammar: one record with empty string children or one
 * string root. No external entities, DTD, processing instructions or fallback. */
static bool legal(uint32_t u){
    return u==9||u==10||u==13||(u>=32&&u<=0xd7ff)||(u>=0xe000&&u<=0xfffd)||(u>=65536&&u<=0x10ffff);
}
static bool utf8(const unsigned char *s,size_t n){
    for(size_t i=0;i<n;){
        unsigned a=s[i++],k=a<128?0:a>=194&&a<=223?1:a>=224&&a<=239?2:a>=240&&a<=244?3:4;
        if(k==4||i+k>n)return false;
        uint32_t u=k?a&((1u<<(6-k))-1):a;
        for(unsigned j=0;j<k;j++){unsigned v=s[i++];if((v&192)!=128)return false;u=u*64+(v&63);}
        if(!legal(u)||(k==2&&u<2048)||(k==3&&u<65536))return false;
    }
    return true;
}
static bool space(const char **s){
    const char *p=*s;*s+=strspn(*s," \t\r\n");return *s!=p;
}
static bool eat(const char **s,const char *token){
    size_t n=strlen(token);if(strncmp(*s,token,n))return false;
    *s+=n;return true;
}
static bool gap(const char **s){
    for(;;){
        space(s);if(!eat(s,"<!--"))return true;
        const char *end=strstr(*s,"--");if(!end||end[2]!='>')return false;*s=end+3;
    }
}
static bool entity(const char **s,uint32_t *val){
    const char *names[]={"amp;","lt;","gt;","quot;","apos;"};
    for(unsigned i=0;i<5;i++)if(eat(s,names[i])){*val=(unsigned char)"&<>\"'"[i];return true;}
    if(!eat(s,"#"))return false;
    unsigned radix=eat(s,"x")?16:10,number=0;
    const char *start=*s;
    while(**s&&**s!=';'){
        unsigned c=(unsigned char)*(*s)++;
        unsigned v=c>='0'&&c<='9'?c-'0':c>='a'&&c<='f'?c-'a'+10:c>='A'&&c<='F'?c-'A'+10:16;
        if(v>=radix||number>(0x10ffff-v)/radix)return false;
        number=number*radix+v;
    }
    *val=number;return *s!=start&&eat(s,";")&&legal(number);
}
static bool quoted(const char **s,char out[PATH_CAP]){
    char quote=**s;if(quote!='\''&&quote!='"')return false;
    (*s)++;size_t n=0;
    while(**s!=quote){
        if(!**s||**s=='<'||(unsigned char)**s<32)return false;
        if(**s!='&'){if(n>=PATH_CAP-1)return false;out[n++]=*(*s)++;continue;}
        (*s)++;uint32_t u;if(!entity(s,&u)||u<32)return false;
        unsigned k=u<128?0:u<2048?1:u<65536?2:3;
        if(n+k+1>=PATH_CAP)return false;
        out[n++]=(char)(k?((k==1?192:k==2?224:240)|(u>>(6*k))):u);
        while(k){--k;out[n++]=(char)(128|((u>>(6*k))&63));}
    }
    (*s)++;out[n]=0;return true;
}
static bool attrs(const char **s,bool decl,char id[PATH_CAP],char value[PATH_CAP]){
    char keys[16][32],temp[PATH_CAP];unsigned count=0;
    id[0]=value[0]=0;
    for(;;){
        bool sep=space(s);
        if(**s=='>'||**s=='/'||**s=='?')return !decl||count>0;
        if(!sep||count>=16)return false;
        size_t n=strspn(*s,"abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-."); 
        if(!n||n>=32||strchr("0123456789-.",**s))return false;
        char *key=keys[count];memcpy(key,*s,n);key[n]=0;*s+=n;
        for(unsigned i=0;i<count;i++)if(!strcmp(key,keys[i]))return false;
        space(s);if(!eat(s,"="))return false;space(s);
        if(!quoted(s,temp))return false;
        if(decl){
            if(!count){if(strcmp(key,"version")||strcmp(temp,"1.0"))return false;}
            else if(!strcmp(key,"encoding")&&count==1){
                if(strcmp(temp,"UTF-8")&&strcmp(temp,"utf-8"))return false;
            }else if(strcmp(key,"standalone")||(strcmp(temp,"yes")&&strcmp(temp,"no")))return false;
        }else if(!strcmp(key,"id"))strcpy(id,temp);
        else if(!strcmp(key,"value"))strcpy(value,temp);
        count++;
    }
}
static bool absolute_path(const char *p,bool last){
    size_t n=strlen(p);
    if(n<4||!((p[0]>='A'&&p[0]<='Z')||(p[0]>='a'&&p[0]<='z'))||p[1]!=':'||
       (p[2]!='/'&&p[2]!='\\')||strpbrk(p+2,":*?\"<>|"))return false;
    for(const char *q=p+3;*q;){
        size_t len=strcspn(q,"/\\");
        if(!len||q[len-1]=='.'||q[len-1]==' ')return false;
        q+=len;if(*q)q++;
    }
    return !last||(n>=7&&!strcmp(p+n-3,".fm"));
}
bool pref_path(const void *xml,size_t n,bool last,char out[PATH_CAP]){
    if(!xml||!out||!n||n>XML_CAP||!utf8(xml,n))return false;
    char *doc=malloc(n+1);if(!doc)return false;
    memcpy(doc,xml,n);doc[n]=0;
    const char *s=doc;char id[PATH_CAP],value[PATH_CAP],chosen[PATH_CAP]={0};
    bool ok=false;
    eat(&s,"\xef\xbb\xbf");
    if(eat(&s,"<?xml")&&(!attrs(&s,true,id,value)||!eat(&s,"?>")))goto done;
    if(!gap(&s))goto done;
    bool root=eat(&s,"<record");
    if(root&&(!attrs(&s,false,id,value)||!eat(&s,">")||!gap(&s)))goto done;
    do{
        if(!eat(&s,"<string")||!attrs(&s,false,id,value))goto done;
        if(!eat(&s,"/>")&&(!eat(&s,">")||!gap(&s)||!eat(&s,"</string>")))goto done;
        if(!strcmp(id,"value")||(!last&&!strcmp(id,"user_data_location"))){
            if(*chosen||!absolute_path(value,last))goto done;
            strcpy(chosen,value);
        }
        if(!gap(&s))goto done;
    }while(root&&strncmp(s,"</record>",9));
    if(root&&(!eat(&s,"</record>")||!gap(&s)))goto done;
    if(*s||!*chosen)goto done;
    strcpy(out,chosen);ok=true;
done:
    free(doc);return ok;
}
