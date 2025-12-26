#include "proxy.h"

int main() {
    ProxyServer proxy(8888);
    proxy.start();
    return 0;
}