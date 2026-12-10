#ifndef BENCH_CLI_PARSE_H
#define BENCH_CLI_PARSE_H
#include <stdint.h>
#include <string.h>
class LineReader {
    char buf[248];
    unsigned length;
    bool lost;
public:
    LineReader(): length(0),lost(false) {}
    char *data(){return buf;}
    int put(int c) {
        if(c=='\r' || c=='\n') {
            int result=lost ? -1 : (length ? 1 : 0);
            buf[length]=0; length=0; lost=false; return result;
        }
        if(c=='\t') c=' ';
        if(c<32 || c>126 || length>=sizeof(buf)-1) lost=true;
        if(!lost) buf[length++]=(char)c;
        return 0;
    }
};
inline int split_args(char *line,char **args,int capacity) {
    int count=0;
    while (*line) {
        while (*line==' ') ++line;
        if (!*line) break;
        if (count==capacity) return -1;
        args[count++]=line;
        while (*line && *line!=' ') ++line;
        if (*line) *line++=0;
    }
    return count;
}
inline bool number(const char *s,uint32_t max,uint32_t &out) {
    if(!*s)return false;
    out=0;
    while(*s) {
        unsigned d=(unsigned)(*s++-'0');
        if(d>9 || d>max || out>(max-d)/10)return false;
        out=out*10+d;
    }
    return true;
}
#endif
