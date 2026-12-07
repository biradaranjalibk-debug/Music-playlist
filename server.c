/* Music Playlist Manager - C Circular Doubly Linked List HTTP backend
   Build on Windows/MSYS2 UCRT64: gcc server.c -o playlist_server.exe -lws2_32
*/
#define _CRT_SECURE_NO_WARNINGS
#include <winsock2.h>
#include <ws2tcpip.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#pragma comment(lib, "ws2_32.lib")
#define PORT 8080
#define BUF 32768
#define TITLE_LEN 100
#define ARTIST_LEN 100

typedef struct Song { char title[TITLE_LEN], artist[ARTIST_LEN]; struct Song *prev, *next; } Song;
typedef enum { REPEAT_OFF, REPEAT_ONE, REPEAT_ALL } RepeatMode;
static Song *head=NULL, *current=NULL;
static RepeatMode repeatMode=REPEAT_ALL;

static void copy_json_string(const char *body,const char *key,char *out,size_t cap){
    char needle[80]; snprintf(needle,sizeof needle,"\"%s\"",key); const char *p=strstr(body,needle); out[0]=0; if(!p)return;
    p=strchr(p,':'); if(!p)return; p++; while(*p && isspace((unsigned char)*p))p++; if(*p!='\"')return; p++;
    size_t n=0; while(*p && *p!='\"' && n+1<cap){ if(*p=='\\' && p[1])p++; out[n++]=*p++; } out[n]=0;
}
static int is_empty(void){return head==NULL;}
static void add_song(const char *title,const char *artist){
    Song *s=(Song*)calloc(1,sizeof(Song)); if(!s)return;
    strncpy(s->title,title,TITLE_LEN-1); strncpy(s->artist,artist,ARTIST_LEN-1);
    if(is_empty()){s->next=s->prev=s;head=current=s;} else {Song *tail=head->prev;s->next=head;s->prev=tail;tail->next=s;head->prev=s;}
}
static void select_song_index(int index){
    if(is_empty() || index<0)return; Song *p=head; for(int i=0;i<index;i++){p=p->next;if(p==head)return;} current=p;
}
static int delete_song(const char *title){
    if(is_empty())return 0; Song *p=head; do { if(strcmp(p->title,title)==0){
        if(p->next==p)head=current=NULL; else {p->prev->next=p->next;p->next->prev=p->prev;if(p==head)head=p->next;if(p==current)current=p->next;} free(p);return 1;
    } p=p->next;}while(p!=head);return 0;
}
static void move_next(void){if(!is_empty() && repeatMode!=REPEAT_ONE && !(repeatMode==REPEAT_OFF && current->next==head))current=current->next;}
static void move_prev(void){if(!is_empty() && repeatMode!=REPEAT_ONE && !(repeatMode==REPEAT_OFF && current==head))current=current->prev;}
static void json_escape(const char *s,char *out,size_t cap){size_t n=0;for(;*s && n+2<cap;s++){if(*s=='"'||*s=='\\')out[n++]='\\';if((unsigned char)*s>=32)out[n++]=*s;}out[n]=0;}
static void playlist_json(char *out,size_t cap){
    size_t n=(size_t)snprintf(out,cap,"{\"repeat\":%d,\"songs\":[",(int)repeatMode);
    if(!is_empty()){Song *p=head;int first=1;do{char t[256],a[256];json_escape(p->title,t,sizeof t);json_escape(p->artist,a,sizeof a);int w=snprintf(out+n,cap>n?cap-n:0,"%s{\"title\":\"%s\",\"artist\":\"%s\",\"current\":%s}",first?"":",",t,a,p==current?"true":"false");if(w<0 || (size_t)w>=cap-n)break;n+=(size_t)w;first=0;p=p->next;}while(p!=head);}
    if(n<cap)snprintf(out+n,cap-n,"]}");
}
static void send_response(SOCKET c,const char *status,const char *type,const char *body){char h[512];int len=(int)strlen(body);snprintf(h,sizeof h,"HTTP/1.1 %s\r\nContent-Type: %s\r\nContent-Length: %d\r\nAccess-Control-Allow-Origin: *\r\nConnection: close\r\nCache-Control: no-store\r\n\r\n",status,type,len);send(c,h,(int)strlen(h),0);send(c,body,len,0);}
static void serve_file(SOCKET c,const char *path){const char *file="index.html",*type="text/html; charset=utf-8";if(strcmp(path,"/style.css")==0){file="style.css";type="text/css; charset=utf-8";}else if(strcmp(path,"/app.js")==0){file="app.js";type="application/javascript; charset=utf-8";}FILE *f=fopen(file,"rb");if(!f){send_response(c,"404 Not Found","text/plain","File not found. Run the server from the project folder.");return;}char *data=(char*)malloc(200000);if(!data){fclose(f);return;}size_t n=fread(data,1,199999,f);data[n]=0;fclose(f);send_response(c,"200 OK",type,data);free(data);}
static void handle_client(SOCKET c){
    char req[BUF];int got=recv(c,req,BUF-1,0);if(got<=0)return;req[got]=0;
    char method[8]={0},path[256]={0};sscanf(req,"%7s %255s",method,path);char *body=strstr(req,"\r\n\r\n");body=body?body+4:"";
    if(strcmp(path,"/api/playlist")==0){char json[16000];playlist_json(json,sizeof json);send_response(c,"200 OK","application/json; charset=utf-8",json);}
    else if(strcmp(method,"POST")==0 && strcmp(path,"/api/add")==0){char t[TITLE_LEN],a[ARTIST_LEN];copy_json_string(body,"title",t,sizeof t);copy_json_string(body,"artist",a,sizeof a);if(t[0])add_song(t,a);char json[16000];playlist_json(json,sizeof json);send_response(c,"200 OK","application/json; charset=utf-8",json);}
    else if(strcmp(method,"POST")==0 && strcmp(path,"/api/select")==0){char *p=strstr(body,"\"index\"");if(p){p=strchr(p,':');if(p)select_song_index(atoi(p+1));}char json[16000];playlist_json(json,sizeof json);send_response(c,"200 OK","application/json; charset=utf-8",json);}
    else if(strcmp(method,"POST")==0 && strcmp(path,"/api/delete")==0){char t[TITLE_LEN];copy_json_string(body,"title",t,sizeof t);int ok=delete_song(t);char json[16000];playlist_json(json,sizeof json);send_response(c,ok?"200 OK":"404 Not Found","application/json; charset=utf-8",json);}
    else if(strcmp(method,"POST")==0 && (strcmp(path,"/api/next")==0||strcmp(path,"/api/prev")==0)){if(path[5]=='n')move_next();else move_prev();char json[16000];playlist_json(json,sizeof json);send_response(c,"200 OK","application/json; charset=utf-8",json);}
    else if(strcmp(method,"POST")==0 && strcmp(path,"/api/repeat")==0){char v[20];copy_json_string(body,"mode",v,sizeof v);if(strcmp(v,"off")==0)repeatMode=REPEAT_OFF;else if(strcmp(v,"one")==0)repeatMode=REPEAT_ONE;else repeatMode=REPEAT_ALL;char json[16000];playlist_json(json,sizeof json);send_response(c,"200 OK","application/json; charset=utf-8",json);}
    else if(strcmp(method,"GET")==0)serve_file(c,path);
    else send_response(c,"404 Not Found","text/plain","Not found");
}
int main(void){WSADATA w;SOCKET server,client;struct sockaddr_in addr;if(WSAStartup(MAKEWORD(2,2),&w)!=0){puts("Winsock startup failed");return 1;}server=socket(AF_INET,SOCK_STREAM,IPPROTO_TCP);if(server==INVALID_SOCKET){puts("Could not create server socket");WSACleanup();return 1;}memset(&addr,0,sizeof addr);addr.sin_family=AF_INET;addr.sin_port=htons(PORT);addr.sin_addr.s_addr=htonl(INADDR_ANY);if(bind(server,(struct sockaddr*)&addr,sizeof addr)==SOCKET_ERROR||listen(server,10)==SOCKET_ERROR){printf("Could not start server on port %d. Is it already in use?\n",PORT);closesocket(server);WSACleanup();return 1;}printf("Music Playlist website is running at http://localhost:%d\nPress Ctrl+C to stop.\n",PORT);while((client=accept(server,NULL,NULL))!=INVALID_SOCKET){handle_client(client);closesocket(client);}closesocket(server);WSACleanup();return 0;}
