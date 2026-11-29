#include "network_config.h"
#ifdef ESP_PLATFORM
#include "lwip/sockets.h"
#else
#include <arpa/inet.h>
#endif
#include <string.h>
static bool host(uint32_t n) { n=ntohl(n); return (n>>24)>0 && (n>>24)!=127 && (n>>24)<224; }
static bool valid(network_config_t c) {
    uint32_t m=ntohl(c.mask),inverse=~m;
    if(!m || inverse<3 || (inverse&(inverse+1))) return false;
    if(!host(c.ip) || !host(c.gateway) || !host(c.dns) || c.ip==c.gateway ||
       (c.ip&c.mask)!=(c.gateway&c.mask) || !(c.ip&~c.mask) || (c.ip&~c.mask)==~c.mask ||
       !(c.gateway&~c.mask) || (c.gateway&~c.mask)==~c.mask) return false;
    return true;
}
bool network_config_parse(network_config_t *out,const char *ip,const char *mask,const char *gateway,const char *dns) {
    network_config_t c={0};
    if(!out || !ip || !mask || !gateway || !dns || inet_pton(AF_INET,ip,&c.ip)!=1 ||
       inet_pton(AF_INET,mask,&c.mask)!=1 || inet_pton(AF_INET,gateway,&c.gateway)!=1 ||
       inet_pton(AF_INET,dns,&c.dns)!=1) return false;
    if (!valid(c)) return false;
    c.enabled=true; *out=c; return true;
}

bool network_config_set_ip(network_config_t *config, const char *ip) {
    if (!config || !config->enabled || !ip) return false;
    network_config_t candidate = *config;
    if (inet_pton(AF_INET, ip, &candidate.ip) != 1 || !valid(candidate)) return false;
    config->ip = candidate.ip;
    return true;
}
