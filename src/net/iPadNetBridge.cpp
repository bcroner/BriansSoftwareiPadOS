#include "bs_net.h"
#include <cstdio>
static int s_tx(const void*, uint32_t l){return (int)l;}
static int s_rx(void*, uint32_t){return 0;}
static void s_mac(uint8_t m[6]){for(int i=0;i<6;i++)m[i]=i+1;}
static void s_log(const char* s){std::fputs(s,stdout);}
void bsipados_net_init(){bs_net_nic_ops_t o={s_tx,s_rx,s_mac,s_log};bs_net_init(&o);}
