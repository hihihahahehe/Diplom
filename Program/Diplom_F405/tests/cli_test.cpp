#include "../Application/cli_parse.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

int main()
{
    LineReader reader;
    char *args[3];
    uint32_t n=0;
    const char command[]=" set_level\t0  100  \r\n";
    for (unsigned i=0; i<sizeof(command)-1; ++i) {
        int result=reader.put(command[i]);
        if (command[i]=='\r') {
            assert(result==1);
            assert(split_args(reader.data(),args,3)==3);
            assert(!strcmp(args[0],"set_level"));
            assert(number(args[1],0,n) && n==0);
            assert(number(args[2],100,n) && n==100);
        } else assert(result==0);
    }
    for (unsigned i=0;i<247;i++) reader.put('a');
    assert(reader.put('\n')==1 && strlen(reader.data())==247);
    for (unsigned i=0;i<248;i++) reader.put('a');
    assert(reader.put('\n')==-1);
    reader.put('X'); reader.put(-2); reader.put('Y');
    assert(reader.put('\r')==-1 && reader.put('\n')==0);
    reader.put('z');
    assert(reader.put('\n')==1 && !strcmp(reader.data(),"z"));
    char too_many[]="a b c d";
    assert(split_args(too_many,args,3)==-1);
    char spaces[]="   ";
    assert(split_args(spaces,args,3)==0);
    assert(number("4294967295",UINT32_MAX,n) && n==UINT32_MAX);
    assert(!number("4294967296",UINT32_MAX,n));
    assert(!number("101",100,n));
    assert(!number("-1",100,n) && !number("0x10",100,n) && !number("",100,n));
    puts("PASS CLI parser, line recovery, argument bounds and unsigned overflow");
}
