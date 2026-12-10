#include "../benchmark.h"
#include <assert.h>
#include <stdio.h>
#include <string>
#include <sstream>
#include <vector>

static uint32_t fake_us;
static bool dwt = true;
uint32_t board_us(void) { return fake_us; }
int benchmark_clock_available(void) { return dwt; }
uint32_t benchmark_clock_overhead(void) { return 11; }
static std::string csv;
static void capture(const char *s) { csv += s; }

static std::vector<std::string> split(const std::string &line) {
    std::vector<std::string> cells;
    size_t i = 0, end;
    while ((end = line.find(',',i)) != std::string::npos) {
        cells.push_back(line.substr(i,end-i));
        i=end+1;
    }
    cells.push_back(line.substr(i));
    return cells;
}
static std::vector<std::string> row(const LinkStats *stats) {
    csv.clear();
    benchmark_csv(capture,stats);
    size_t end = csv.find("\r\n");
    assert(end != std::string::npos && csv.size() > end+4);
    std::vector<std::string> fields = split(csv.substr(end+2,csv.size()-end-4));
    assert(fields.size() == split(csv.substr(0,end)).size());
    return fields;
}
int main() {
    benchmark_reset();
    assert(benchmark_count(0) == Error && benchmark_count(1000001) == Error);
    assert(benchmark_count(4) == Ok);
    uint32_t t = 0xfffffff0U;
    assert(benchmark_start(Receiver,Uart,Hmac,115200,t)==Error);
    assert(benchmark_start(Sender,NoLink,Hmac,115200,t)==Error);
    assert(benchmark_start(Sender,Uart,Hmac,115200,t)==Ok);
    assert(benchmark_count(3)==Busy);
    assert(benchmark_due(t) && !benchmark_due(t+1));
    benchmark_crypto(0xfffffffeU);
    benchmark_crypto_verify(100);
    benchmark_sent(t+2,44);
    benchmark_sent(t+3,44);
    benchmark_reject_observed();
    benchmark_finish(BM_ACCEPT,t+100);
    assert(!benchmark_due(t+49999) && benchmark_due(t+50000));
    benchmark_crypto(0xfffffffeU);
    benchmark_sent(t+50001,44);
    benchmark_finish(BM_ACCEPT,t+50051);
    assert(benchmark_due(t+100000));
    benchmark_sent(t+100001,44);
    assert(!benchmark_expired(t+119999) && benchmark_expired(t+120000));
    benchmark_finish(BM_TIMEOUT,t+120000);
    assert(benchmark_due(t+150000));
    benchmark_finish(BM_ERROR,t+150001);
    assert(!benchmark_running());
    LinkStats stats = {3,2,0,1,5,230};
    std::vector<std::string> fields = row(&stats);
    assert(fields[4]=="uart" && fields[8]=="4" && fields[9]=="3");
    assert(fields[10]=="2" && fields[11]=="2" && fields[13]=="1" && fields[14]=="1");
    assert(fields[12]=="1");
    assert(fields[15]=="150001" && fields[16]=="132" && fields[17]=="230");
    assert(fields[18]=="5" && fields[19].empty() && fields[20].empty());
    assert(fields[24]=="2" && fields[25]=="51" && fields[26]=="100" && fields[27]=="151" && fields[28]=="75.500");
    assert(fields[32]=="8589934588" && fields[34]=="1");
    dwt = false;
    assert(benchmark_start(Sender,Can,Base,500000,0)==Ok);
    assert(benchmark_due(0));
    benchmark_crypto(50);
    benchmark_sent(1,28);
    fake_us=75;
    benchmark_stop();
    fields = row(0);
    assert(fields[10].empty() && fields[17].empty() && fields[21]=="stopped");
    assert(fields[22]=="0" && fields[23].empty() && fields[29]=="0" && fields[30].empty());
    puts("series: rollover, deadlines, cancellation, sums, distributions, CSV OK");
}
