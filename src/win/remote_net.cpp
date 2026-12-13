// remote_net.cpp — 리모컨이 받을 네트워크 고르기: Windows 가 '공용'으로 보는 네트워크(카페 Wi-Fi 등)의 어댑터는 뺌
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <iphlpapi.h>
#include <objbase.h>
#include <netlistmgr.h>

#include <cstdio>
#include <map>
#include <string>
#include <vector>

#include "remote_server.h"

namespace remote {
namespace {
std::string guidStr(const GUID& g) {
    char b[64];
    snprintf(b, sizeof b, "{%08lX-%04X-%04X-%02X%02X-%02X%02X%02X%02X%02X%02X}", (unsigned long)g.Data1, g.Data2, g.Data3,
             g.Data4[0], g.Data4[1], g.Data4[2], g.Data4[3], g.Data4[4], g.Data4[5], g.Data4[6], g.Data4[7]);
    return b;
}
std::string upper(std::string s) { for (auto& c : s) c = (char)toupper((unsigned char)c); return s; }
}  // namespace

// 개인·도메인 네트워크에 붙은 이 PC 의 IPv4 주소. known=false 면 네트워크 종류를 알 수 없음 (그땐 모두 받음)
std::vector<std::string> privateAddresses(bool& known, bool& anyPublic) {
    known = false; anyPublic = false;
    std::map<std::string, int> cat;   // 어댑터 GUID → 네트워크 종류
    INetworkListManager* nlm = nullptr;
    if (FAILED(CoCreateInstance(__uuidof(NetworkListManager), nullptr, CLSCTX_ALL, __uuidof(INetworkListManager), (void**)&nlm)) || !nlm) return {};
    IEnumNetworkConnections* en = nullptr;
    if (SUCCEEDED(nlm->GetNetworkConnections(&en)) && en) {
        known = true;
        INetworkConnection* c = nullptr; ULONG got = 0;
        while (en->Next(1, &c, &got) == S_OK && got == 1 && c) {
            GUID id{}; INetwork* net = nullptr;
            if (SUCCEEDED(c->GetAdapterId(&id)) && SUCCEEDED(c->GetNetwork(&net)) && net) {
                NLM_NETWORK_CATEGORY nc = NLM_NETWORK_CATEGORY_PUBLIC;
                if (FAILED(net->GetCategory(&nc))) nc = NLM_NETWORK_CATEGORY_PUBLIC;
                cat[upper(guidStr(id))] = (int)nc;
                net->Release();
            }
            c->Release(); c = nullptr;
        }
        en->Release();
    }
    nlm->Release();
    if (!known) return {};
    std::vector<std::string> out;
    ULONG len = 16384; std::vector<unsigned char> buf(len);
    const ULONG flags = GAA_FLAG_SKIP_ANYCAST | GAA_FLAG_SKIP_MULTICAST | GAA_FLAG_SKIP_DNS_SERVER;
    ULONG r = GetAdaptersAddresses(AF_INET, flags, nullptr, (IP_ADAPTER_ADDRESSES*)buf.data(), &len);
    if (r == ERROR_BUFFER_OVERFLOW) { buf.resize(len); r = GetAdaptersAddresses(AF_INET, flags, nullptr, (IP_ADAPTER_ADDRESSES*)buf.data(), &len); }
    if (r != NO_ERROR) { known = false; return {}; }
    for (auto* a = (IP_ADAPTER_ADDRESSES*)buf.data(); a; a = a->Next) {
        if (a->OperStatus != IfOperStatusUp || a->IfType == IF_TYPE_SOFTWARE_LOOPBACK) continue;
        auto it = cat.find(upper(a->AdapterName ? a->AdapterName : ""));
        const bool priv = it != cat.end() && it->second != (int)NLM_NETWORK_CATEGORY_PUBLIC;   // 모르는 어댑터(네트워크 없음)는 막음
        for (auto* u = a->FirstUnicastAddress; u; u = u->Next) {
            const sockaddr_in* sa = (const sockaddr_in*)u->Address.lpSockaddr;
            if (sa->sin_family != AF_INET) continue;
            const unsigned char* b = (const unsigned char*)&sa->sin_addr;
            if (b[0] == 127 || (b[0] == 169 && b[1] == 254)) continue;
            char ip[32]; snprintf(ip, sizeof ip, "%u.%u.%u.%u", b[0], b[1], b[2], b[3]);
            if (priv) out.push_back(ip); else if (it != cat.end()) anyPublic = true;
        }
    }
    return out;
}
}  // namespace remote
